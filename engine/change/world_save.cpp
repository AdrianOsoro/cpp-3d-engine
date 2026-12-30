#include "engine/change/world_save.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <condition_variable>
#include <stdexcept>
#include <system_error>

#include "engine/base/sealed_file.hpp"
#include "engine/change/changes_file.hpp"
#include "engine/change/difference.hpp"

// The files in the folder of a save:
//   world                nothing but its version; it says that this folder is a save, and when it was last opened
//   changes/X_Z.changes  what differs in region X, Z, see changes_file.hpp
//   kept/NAME            what the game wants to keep
// All of them are sealed files, see base/sealed_file.hpp.

namespace engine {

using namespace saved;

namespace {

namespace fs = std::filesystem;

constexpr std::uint32_t kVersion = 1;
constexpr double kSaveEvery = 3;  // seconds
constexpr std::string_view kWorldFile = "VOXW", kChangesFile = "VOXC", kKeptFile = "VOXK";

void check_kept_name(std::string_view name) {
    const auto good = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; };
    if (name.empty() || name.size() > 64 || !std::ranges::all_of(name, good)) {
        throw std::invalid_argument("what is kept has a name of small letters, digits and -");
    }
}

}  // namespace

struct WorldSave::Shared {
    struct ChangedRegion {
        Sections sections;
        std::uint64_t land = 0;  // the checksum of the region file on which all of them were made; 0 if it is not known
        bool unsaved = false;
    };
    struct Kept {
        std::optional<Bytes> what;
        bool unsaved = false;
    };

    fs::path folder;
    int region_sections = 1;
    int lock = -1;  // keeps other programs out

    std::mutex mutex;  // for everything down to `saving`; never held while a file is read or written
    std::map<std::pair<int, int>, ChangedRegion> regions;
    std::map<std::string, Kept, std::less<>> kept;
    Names names;  // of this save: the regions, the world and the files each number them in their own way
    std::vector<CellId> own_number;  // for each number of the world's names
    std::vector<std::string> problems;
    bool saving = false;  // an errand is under way
    std::condition_variable saved;

    std::mutex one_saves;   // so that an older state never overwrites a newer one

    ~Shared() { unlock(); }
    void unlock() {
        if (lock >= 0) {
            ::close(std::exchange(lock, -1));  // and with it the lock
        }
    }
    fs::path file_of(int x, int z) const { return folder / "changes" / (std::to_string(x) + "_" + std::to_string(z) + ".changes"); }

    void add_problem(std::string problem) {
        const std::scoped_lock hold(mutex);
        if (!std::ranges::contains(problems, problem)) {
            problems.push_back(std::move(problem));
        }
    }

    // Reads what was saved of a region, if that has not been done yet.
    void read(int x, int z) {
        {
            const std::scoped_lock hold(mutex);
            if (regions.contains({x, z})) {
                return;
            }
        }
        ChangedRegion region;
        const fs::path path = file_of(x, z);
        if (const std::optional<Unsealed> file = read_sealed(path, kChangesFile, kVersion)) {
            if (!file->problem.empty()) {
                add_problem(file->problem + (file->version == 0 ? ": what was changed there is lost" : ": an older save was used"));
            }
            if (file->version != 0) {
                try {
                    ReadChanges changes = from_bytes(file->content, x, z, region_sections, names);
                    region.sections = std::move(changes.sections);
                    region.land = changes.land;
                } catch (const std::exception& error) {
                    throw std::runtime_error(path.string() + " cannot be used: " + error.what());
                }
            }
        }
        const std::scoped_lock hold(mutex);
        regions.try_emplace({x, z}, std::move(region));
    }

    struct RegionCopy {
        std::vector<std::pair<Int3, std::shared_ptr<const Difference>>> sections;
        std::uint64_t land = 0;
    };
    RegionCopy copy_of(int x, int z) {  // the mutex must be held
        ChangedRegion& region = regions.at({x, z});
        RegionCopy out{{}, region.land};
        out.sections.reserve(region.sections.size());
        for (auto& [place, difference] : region.sections) {
            // While some do not fit, the changes belong to two lands, and have to be compared with either.
            out.land = difference->misfits.empty() ? out.land : 0;
            out.sections.emplace_back(place, difference.share());
        }
        return out;
    }

    // The differences of a region, packed. The packing is done without holding up those who change the world.
    PackedSections sections_of(int x, int z) {
        RegionCopy copy;
        {
            const std::scoped_lock hold(mutex);
            copy = copy_of(x, z);
        }
        return packed(x, z, copy);
    }
    PackedSections packed(int x, int z, const RegionCopy& copy) {
        PackedSections out;
        out.reserve(copy.sections.size());
        std::vector<std::shared_ptr<Difference>> together(copy.sections.size());
        for (std::size_t i = 0; i < copy.sections.size(); ++i) {
            const auto& [place, old] = copy.sections[i];
            out.emplace_back(place, merged(*old));
            if (!old->since.empty()) {
                together[i] = std::make_shared<Difference>(Difference{out.back().second, {}, left_after(*old), old->merges + 1});
            }
        }
        // Next time only what comes from now on has to be merged. The frame may want to note something meanwhile, so the mutex is
        // held for some at a time; and what is replaced is let go without it.
        constexpr std::size_t kAtOnce = 64;
        std::vector<std::shared_ptr<const Difference>> replaced;
        replaced.reserve(copy.sections.size());
        for (std::size_t from = 0; from < copy.sections.size(); from += kAtOnce) {
            const std::scoped_lock hold(mutex);
            Sections& sections = regions.at({x, z}).sections;
            for (std::size_t i = from; i < std::min(from + kAtOnce, copy.sections.size()); ++i) {
                const auto& [place, old] = copy.sections[i];
                SharedDifference& now = sections.at(place);
                if (!together[i] || now->merges != old->merges) {
                    continue;  // nothing to do, or somebody else has done it meanwhile
                }
                if (!now.is(old)) {  // more was noted, but only at the end
                    together[i]->since.assign(now->since.begin() + static_cast<std::ptrdiff_t>(old->since.size()), now->since.end());
                    together[i]->misfits = left_after(*old, now->misfits);
                }
                replaced.push_back(now.put(std::move(together[i])));
            }
        }
        return out;
    }

    // Everything that is new, all of the same moment.
    struct Unsaved {
        std::vector<std::pair<std::pair<int, int>, RegionCopy>> regions;
        std::vector<std::pair<std::string, Bytes>> kept;
    };
    std::optional<Unsaved> waiting;  // copied for an errand that has not begun yet

    Unsaved all_unsaved() {  // the mutex must be held
        Unsaved out;
        if (waiting) {  // the errand would write its older copy over this one, so this one takes all of it
            mark_unsaved(*waiting);
            waiting.reset();
        }
        // Counts as saved from here on: what is changed meanwhile is unsaved again.
        for (auto& [key, region] : regions) {
            if (std::exchange(region.unsaved, false)) {
                out.regions.emplace_back(key, copy_of(key.first, key.second));
            }
        }
        for (auto& [name, one] : kept) {
            if (std::exchange(one.unsaved, false)) {
                out.kept.emplace_back(name, one.what.value());
            }
        }
        return out;
    }

    void mark_unsaved(const Unsaved& unsaved) {  // the mutex must be held
        for (const auto& entry : unsaved.regions) {
            regions.at(entry.first).unsaved = true;
        }
        for (const auto& entry : unsaved.kept) {
            kept.find(entry.first)->second.unsaved = true;
        }
    }

    // All that is new, or only what waits for the errand. All of it is saved or nothing. Returns what went wrong; then it stays unsaved.
    std::string save(bool only_waiting) {
        const std::scoped_lock alone(one_saves);
        Unsaved unsaved;
        {
            const std::scoped_lock hold(mutex);
            unsaved = only_waiting ? std::exchange(waiting, std::nullopt).value_or(Unsaved{}) : all_unsaved();
        }
        try {
            std::vector<SealedFile> files;
            for (const auto& [key, copy] : unsaved.regions) {
                const auto [x, z] = key;
                files.push_back({file_of(x, z), kChangesFile, kVersion, to_bytes(x, z, copy.land, packed(x, z, copy), names)});
            }
            for (const auto& [name, what] : unsaved.kept) {
                files.push_back({folder / "kept" / name, kKeptFile, kVersion, what});
            }
            write_sealed_together(folder / "together", folder / "world", files);
            return {};
        } catch (const std::exception& error) {
            const std::scoped_lock hold(mutex);
            mark_unsaved(unsaved);
            return error.what();
        }
    }

    bool has_unsaved() const {
        const auto unsaved = [](const auto& entry) { return entry.second.unsaved; };
        return waiting || std::ranges::any_of(regions, unsaved) || std::ranges::any_of(kept, unsaved);
    }
};

WorldSave::WorldSave(fs::path folder, int region_edge) : shared_(std::make_shared<Shared>()) {
    if (region_edge <= 0 || region_edge % kSectionEdge != 0) {
        throw std::invalid_argument("a region must be made of whole sections");
    }
    shared_->folder = std::move(folder);
    shared_->region_sections = region_edge / kSectionEdge;
    try {
        fs::create_directories(shared_->folder / "changes");
        fs::create_directories(shared_->folder / "kept");
    } catch (const fs::filesystem_error& error) {
        throw std::runtime_error("cannot save in " + shared_->folder.string() + ": " + error.code().message());
    }
    // Two programs that save the same world would undo each other's work.
    const fs::path lock = shared_->folder / "lock";
    shared_->lock = ::open(lock.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (shared_->lock < 0) {
        throw std::runtime_error("cannot write " + lock.string() + ": " + std::system_category().message(errno));
    }
    if (::flock(shared_->lock, LOCK_EX | LOCK_NB) != 0) {
        throw std::runtime_error(errno == EWOULDBLOCK ? shared_->folder.filename().string() + " is already being played in another window"
                                                      : "cannot lock " + lock.string() + ": " + std::system_category().message(errno));
    }
    if (const std::string problem = finish_together(shared_->folder / "together"); !problem.empty()) {
        shared_->add_problem(shared_->folder.filename().string() + ": " + problem);
    }
    const fs::path world = shared_->folder / "world";
    std::uint64_t starts = 0;
    if (const auto file = read_sealed(world, kWorldFile, kVersion)) {
        if (!file->problem.empty()) {
            shared_->add_problem(file->problem);
        }
        if (file->content.size() == sizeof starts) {
            starts = ByteReader(file->content).number<std::uint64_t>();
        }
    }
    // Another content at each start: see `witness` in write_sealed_together(). Programs from before that wrote nothing in here.
    ByteWriter content;
    content.number(starts + 1);
    write_sealed(world, kWorldFile, kVersion, content.view());
}

WorldSave::~WorldSave() {
    std::unique_lock hold(shared_->mutex);
    shared_->saved.wait(hold, [this] { return !shared_->saving; });
    shared_->unlock();  // here, since the errand may hold the rest a moment longer, and the world may be opened again at once
}

void WorldSave::apply_to(int x, int z, Region& region) {
    shared_->read(x, z);
    const std::uint64_t land = checksum_of(region);
    const PackedSections sections = shared_->sections_of(x, z);
    bool another = false;
    {
        const std::scoped_lock hold(shared_->mutex);
        another = shared_->regions.at({x, z}).land != land;
    }
    const Misfits misfits = put_into(region, sections, shared_->names, another);
    std::size_t count = 0;
    {
        const std::scoped_lock hold(shared_->mutex);
        Shared::ChangedRegion& changed = shared_->regions.at({x, z});
        for (auto& [place, difference] : changed.sections) {
            const auto found = misfits.find(place);
            if (found != misfits.end() || !difference->misfits.empty()) {
                difference.change().misfits = found == misfits.end() ? std::vector<std::uint16_t>() : found->second;
            }
            count += difference->misfits.size();
        }
        changed.land = count == 0 ? land : 0;
    }
    if (count > 0) {
        shared_->add_problem("The land of region " + std::to_string(x) + ", " + std::to_string(z) + " was made anew, and " + std::to_string(count) +
                             " changed cells do not fit there any more. They are kept in the save.");
    }
}

std::vector<WorldSave::Misfit> WorldSave::misfits() {
    // Nothing here may wait for a save under way: the frame waits for this answer.
    const std::scoped_lock hold(shared_->mutex);
    std::vector<Misfit> out;
    const auto name = [&](CellId id) { return id == kUnknown ? std::string() : shared_->names.name(id); };
    for (const auto& [key, region] : shared_->regions) {
        for (const auto& [place, difference] : region.sections) {
            if (difference->misfits.empty()) {
                continue;
            }
            const SectionReader now(difference->packed.now), before(difference->packed.before);
            for (const std::uint16_t index : difference->misfits) {
                if (!std::ranges::contains(difference->since, index, &Since::index)) {
                    out.push_back({place * kSectionEdge + Int3{index & 31, index >> 10, index >> 5 & 31}, name(before.at(index)), name(now.at(index))});
                }
            }
        }
    }
    return out;
}

void WorldSave::note(std::span<const Change> done, const Names& names) {
    const int edge = shared_->region_sections * kSectionEdge;
    const auto region_of = [&](const Change& change) { return std::pair{floor_div(change.cell.x, edge), floor_div(change.cell.z, edge)}; };
    for (std::size_t i = 0; i < done.size();) {  // most changes of a step lie in one region
        const auto key = region_of(done[i]);
        shared_->read(key.first, key.second);
        const std::scoped_lock hold(shared_->mutex);
        Shared::ChangedRegion& region = shared_->regions.at(key);
        region.unsaved = true;
        for (; i < done.size() && region_of(done[i]) == key; ++i) {
            const auto own = [&](CellId id) {
                for (std::size_t next = shared_->own_number.size(); id != kUnknown && next <= id; ++next) {
                    shared_->own_number.push_back(shared_->names.number(names.name(static_cast<CellId>(next))));
                }
                return id == kUnknown ? CellId{kUnknown} : shared_->own_number[id];
            };
            const Int3 cell = done[i].cell, place = floor_div(cell, kSectionEdge), in = cell - place * kSectionEdge;
            region.sections[place].change().since.push_back({static_cast<std::uint16_t>(cell_index(in.x, in.y, in.z)), own(done[i].after), own(done[i].before)});
        }
    }
}

void WorldSave::keep(std::string_view name, Bytes what) {
    check_kept_name(name);
    const std::scoped_lock hold(shared_->mutex);
    Shared::Kept& kept = shared_->kept[std::string(name)];
    kept.unsaved = kept.unsaved || kept.what != what;
    kept.what = std::move(what);
}

std::optional<Bytes> WorldSave::kept(std::string_view name) {
    check_kept_name(name);
    {
        const std::scoped_lock hold(shared_->mutex);
        if (const auto known = shared_->kept.find(name); known != shared_->kept.end()) {
            return known->second.what;
        }
    }
    const std::optional<Unsealed> file = read_sealed(shared_->folder / "kept" / name, kKeptFile, kVersion);
    if (!file) {
        return std::nullopt;
    }
    if (!file->problem.empty()) {
        shared_->add_problem(file->problem);
    }
    if (file->version == 0) {
        return std::nullopt;
    }
    const std::scoped_lock hold(shared_->mutex);
    return shared_->kept.try_emplace(std::string(name), Shared::Kept{file->content, false}).first->second.what;
}

std::string WorldSave::save() { return shared_->save(false); }

void WorldSave::update(double seconds, Errands& errands) {
    since_save_ += seconds;
    if (since_save_ < kSaveEvery) {
        return;
    }
    {
        const std::scoped_lock hold(shared_->mutex);
        if (shared_->saving || !shared_->has_unsaved()) {
            return;
        }
        shared_->saving = true;
        // Copied here, between two steps, and not in the errand: that would find half of a step's changes.
        shared_->waiting = shared_->all_unsaved();
    }
    since_save_ = 0;
    // The save is over when the errand is gone, whether it was done or dropped with others that had not begun.
    struct UnderWay {
        std::shared_ptr<Shared> shared;
        explicit UnderWay(std::shared_ptr<Shared> of) : shared(std::move(of)) {}
        UnderWay(const UnderWay&) = delete;
        UnderWay& operator=(const UnderWay&) = delete;
        ~UnderWay() {
            const std::scoped_lock hold(shared->mutex);
            shared->saving = false;
            shared->saved.notify_all();
        }
    };
    errands.send([under_way = std::make_shared<UnderWay>(shared_)] {
        Shared* const shared = under_way->shared.get();
        std::string wrong;
        try {
            wrong = shared->save(true);
        } catch (const std::exception& error) {
            wrong = error.what();
        }
        if (!wrong.empty()) {
            shared->add_problem(std::move(wrong));
        }
    });
}

bool WorldSave::is_idle() const {
    const std::scoped_lock hold(shared_->mutex);
    return !shared_->saving;
}

std::vector<std::string> WorldSave::take_problems() {
    const std::scoped_lock hold(shared_->mutex);
    return std::exchange(shared_->problems, {});
}

}  // namespace engine
