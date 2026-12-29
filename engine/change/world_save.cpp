#include "engine/change/world_save.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <condition_variable>
#include <cstdlib>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <unordered_map>

#include "engine/base/sealed_file.hpp"

// The files in the folder of a save:
//   world                nothing but its version; it says that this folder is a save, and when it was last opened
//   changes/X_Z.changes  what differs in region X, Z:
//                        i32 x, i32 z, u64 checksum of the land as the region file has it, or 0 if the changes were made on
//                        different ones, u32 number of names, each name as u16 length and text, u32 number of sections, and for
//                        each i32 x3 place in sections and then two sections: what the changed cells hold now, and what the land
//                        had there. Each is u32 length and its bytes as in section.cpp, or length 0 and u16 number of the name
//                        that fills it. The number 0xffff means in the first that the cell is as in the region file, and in the
//                        second that nobody knows.
//   kept/NAME            what the game wants to keep
// All of them are sealed files, see base/sealed_file.hpp.

namespace engine {

namespace {

namespace fs = std::filesystem;

constexpr std::uint32_t kVersion = 1;
constexpr double kSaveEvery = 3;  // seconds
constexpr std::string_view kWorldFile = "VOXW", kChangesFile = "VOXC", kKeptFile = "VOXK";
constexpr CellId kAsBefore = kUnknown;

struct Both {
    PackedSection now{kAsBefore}, before{kUnknown};  // `before`: what the land had where `now` holds something
};
struct Since {
    std::uint16_t index = 0;
    CellId now = 0, before = 0;
};
struct Difference {
    Both packed;
    std::vector<Since> since;            // what was changed since then, in order
    std::vector<std::uint16_t> misfits;  // cells of `packed` that the land does not fit, rising
    std::uint64_t merges = 0;            // how often `since` has gone into `packed`
};
// A save must hold one moment, and the frame waits while that is taken: so it takes only pointers. A difference that a save may
// be looking at is never changed again; who wants to change it puts a copy in its place.
class SharedDifference {
public:
    const Difference& operator*() const { return *difference_; }
    const Difference* operator->() const { return difference_.get(); }
    std::shared_ptr<const Difference> share() {
        shared_ = true;
        return difference_;
    }
    bool is(const std::shared_ptr<const Difference>& other) const { return difference_ == other; }
    Difference& change() {
        if (std::exchange(shared_, false)) {
            difference_ = std::make_shared<Difference>(*difference_);
        }
        return *difference_;
    }
    std::shared_ptr<const Difference> put(std::shared_ptr<Difference> fresh) {  // returns the old one
        shared_ = false;
        return std::exchange(difference_, std::move(fresh));
    }

private:
    std::shared_ptr<Difference> difference_ = std::make_shared<Difference>();
    bool shared_ = false;  // not use_count(): that may already say 1 while the last reader's work is not yet seen here
};
using Sections = std::map<Int3, SharedDifference>;
using PackedSections = std::vector<std::pair<Int3, Both>>;  // by rising place

Both merged(const Difference& difference) {
    if (difference.since.empty()) {
        return difference.packed;
    }
    thread_local Cells now, before;
    difference.packed.now.unpack(now);
    difference.packed.before.unpack(before);
    std::vector<std::uint16_t> misfits = difference.misfits;
    for (const Since& change : difference.since) {
        // Only the first change of a cell met the land itself. So does one where an older change was never put in.
        const bool misfit = std::erase(misfits, change.index) > 0;
        if (now[change.index] == kAsBefore || misfit) {
            before[change.index] = change.before;
        }
        now[change.index] = change.now;
    }
    return {PackedSection::pack(now), PackedSection::pack(before)};
}

// The misfits that are none any more, because the cell was changed again, are left out.
std::vector<std::uint16_t> left_after(const Difference& difference, std::vector<std::uint16_t> misfits) {
    for (const Since& change : difference.since) {
        std::erase(misfits, change.index);
    }
    return misfits;
}
std::vector<std::uint16_t> left_after(const Difference& difference) { return left_after(difference, difference.misfits); }

// Never 0, which stands for "not known".
std::uint64_t checksum_of(const Region& region) {
    ByteWriter all;
    for (const int number : {region.low.x, region.low.y, region.low.z, region.high.x, region.high.y, region.high.z}) {
        all.signed_number(number);
    }
    for (const std::string& name : region.names) {
        all.text(name);
    }
    for (const PackedSection& section : region.sections) {
        all.number(section.same_everywhere() ? std::uint64_t{section.everywhere()} : checksum(section.bytes()));
    }
    return std::max<std::uint64_t>(checksum(all.view()), 1);
}

Bytes to_bytes(int x, int z, std::uint64_t land, const PackedSections& sections, const Names& names) {
    // Only the names that occur, so that a small change makes a small file.
    std::map<CellId, CellId> numbers;
    ByteWriter list;
    for (const auto& [place, both] : sections) {
        for (const PackedSection* section : {&both.now, &both.before}) {
            for (const CellId id : section->kinds()) {
                if (id != kUnknown && numbers.try_emplace(id, static_cast<CellId>(numbers.size())).second) {
                    list.text(names.name(id));
                }
            }
        }
    }
    std::vector<CellId> new_ids(names.size());
    for (const auto& [id, number] : numbers) {
        new_ids[id] = number;
    }
    ByteWriter out;
    out.signed_number(x);
    out.signed_number(z);
    out.number(land);
    out.number(static_cast<std::uint32_t>(numbers.size()));
    out.bytes(list.view());
    out.number(static_cast<std::uint32_t>(sections.size()));
    for (const auto& [place, both] : sections) {
        out.signed_number(place.x);
        out.signed_number(place.y);
        out.signed_number(place.z);
        for (const PackedSection* section : {&both.now, &both.before}) {
            const PackedSection written = section->renumbered(new_ids);
            out.number(static_cast<std::uint32_t>(written.bytes().size()));
            if (written.same_everywhere()) {
                out.number(written.everywhere());
            } else {
                out.bytes(written.bytes());
            }
        }
    }
    return out.take();
}

PackedSection section_from(ByteReader& in, std::span<const CellId> own) {
    const auto length = in.number<std::uint32_t>();
    if (length == 0) {
        const auto id = in.number<std::uint16_t>();
        if (id >= own.size() && id != kUnknown) {
            throw std::runtime_error("it uses a number without a name");
        }
        return PackedSection(id).renumbered(own);
    }
    const ByteView raw = in.bytes(length);
    return PackedSection::from_bytes(Bytes(raw.begin(), raw.end()), own.size()).renumbered(own);
}

struct ReadChanges {
    std::uint64_t land = 0;
    Sections sections;
};
ReadChanges from_bytes(ByteView bytes, int x, int z, int region_sections, Names& names) {
    ByteReader in(bytes);
    if (in.signed_number() != x || in.signed_number() != z) {
        throw std::runtime_error("it belongs to another region");
    }
    ReadChanges out;
    out.land = in.number<std::uint64_t>();
    std::vector<CellId> own;
    for (auto left = in.number<std::uint32_t>(); left > 0; --left) {
        own.push_back(names.number(in.text()));
    }
    for (auto left = in.number<std::uint32_t>(); left > 0; --left) {
        Int3 place;
        place.x = in.signed_number();
        place.y = in.signed_number();
        place.z = in.signed_number();
        Both both;
        both.now = section_from(in, own);
        both.before = section_from(in, own);
        if (floor_div(place.x, region_sections) != x || floor_div(place.z, region_sections) != z) {
            throw std::runtime_error("it holds cells of another region");
        }
        out.sections[place].change().packed = std::move(both);
    }
    return out;
}

using Misfits = std::map<Int3, std::vector<std::uint16_t>>;  // by section

// Puts the changed cells into a region, whose names may be in another order. If the land is `another` one than that on which
// they were changed, only where it still has what they replaced. Returns the rest.
Misfits put_into(Region& region, const PackedSections& sections, const Names& names, bool another) {
    Misfits misfits;
    if (sections.empty()) {
        return misfits;
    }
    // Someone may have built higher than the region was.
    const Box3 old = region.box();
    int top = old.low.y + old.count.y;
    for (const auto& [place, both] : sections) {
        top = std::max(top, place.y + 1);
    }
    if (top > old.low.y + old.count.y) {
        Region higher{region.low, {region.high.x, top * kSectionEdge, region.high.z}, std::move(region.names), {}, std::move(region.notes)};
        const Box3 box = higher.box();
        higher.sections.resize(box.size());
        for (std::size_t i = 0; i < old.size(); ++i) {
            higher.sections[box.index(old.place(i))] = std::move(region.sections[i]);
        }
        region = std::move(higher);
    }
    std::unordered_map<std::string, CellId> known;
    for (std::size_t i = 0; i < region.names.size(); ++i) {
        known.emplace(region.names[i], static_cast<CellId>(i));
    }
    std::unordered_map<CellId, CellId> number_of;
    const auto in_region = [&](CellId id) {
        const auto [entry, added] = number_of.try_emplace(id);
        if (added) {
            const std::string name = names.name(id);
            if (region.names.size() >= kUnknown) {
                throw std::runtime_error("the region has too many names");
            }
            const auto [place, fresh] = known.try_emplace(name, static_cast<CellId>(region.names.size()));
            if (fresh) {
                region.names.push_back(name);
            }
            entry->second = place->second;
        }
        return entry->second;
    };
    const Box3 box = region.box();
    // What the land has at a place, as one of the save's names would be called there. Does not add names to the region.
    const auto is_there = [&](CellId there, CellId wanted) {
        const auto found = wanted == kUnknown ? known.end() : known.find(names.name(wanted));
        return wanted == kUnknown || (found != known.end() && found->second == there);
    };
    thread_local Cells changed, before, cells;
    for (const auto& [place, both] : sections) {
        const bool below = !box.contains(place);  // the region does not reach so deep any more
        both.now.unpack(changed);
        both.before.unpack(before);
        if (!below) {
            region.sections[box.index(place)].unpack(cells);
        }
        for (std::size_t i = 0; i < kSectionCells; ++i) {
            if (changed[i] == kAsBefore) {
                continue;
            }
            if (below || (another && !is_there(cells[i], before[i]))) {
                misfits[place].push_back(static_cast<std::uint16_t>(i));
            } else {
                cells[i] = in_region(changed[i]);
            }
        }
        if (!below) {
            region.sections[box.index(place)] = PackedSection::pack(cells);
        }
    }
    // The words on a sign go with the sign.
    std::erase_if(region.notes, [&](const Note& note) {
        const Int3 place = floor_div(note.at, kSectionEdge), in = note.at - place * kSectionEdge;
        const auto found = std::ranges::lower_bound(sections, place, {}, [](const auto& entry) { return entry.first; });
        const auto index = static_cast<std::uint16_t>(cell_index(in.x, in.y, in.z));
        if (found == sections.end() || found->first != place || SectionReader(found->second.now).at(index) == kAsBefore) {
            return false;
        }
        const auto misfit = misfits.find(place);
        return misfit == misfits.end() || !std::ranges::contains(misfit->second, index);
    });
    return misfits;
}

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

bool SavedWorlds::is_good_name(std::string_view name) {
    const auto good = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == ' '; };
    return !name.empty() && name.size() <= 32 && name.front() != ' ' && name.back() != ' ' && std::ranges::all_of(name, good);
}

fs::path SavedWorlds::folder_of(std::string_view name) const {
    if (!is_good_name(name)) {
        throw std::invalid_argument("a world's name is made of 1 to 32 letters, digits, spaces and -");
    }
    return folder_ / name;
}

bool SavedWorlds::exists(std::string_view name) const {
    std::error_code ignored;
    return is_good_name(name) && (fs::exists(folder_ / name / "world", ignored) || fs::exists(older_of(folder_ / name / "world"), ignored));
}

std::vector<SavedWorlds::World> SavedWorlds::list() const {
    std::vector<World> worlds;
    std::error_code problem;
    for (fs::directory_iterator at(folder_, problem), end; !problem && at != end; at.increment(problem)) {
        const std::string name = at->path().filename().string();
        if (!exists(name)) {
            continue;
        }
        World world{name, fs::file_time_type::min()};
        for (const char* part : {"world", "changes", "kept"}) {  // a folder's time is that of the last new file in it
            std::error_code missing;
            if (const auto time = fs::last_write_time(at->path() / part, missing); !missing) {
                world.last_played = std::max(world.last_played, time);
            }
        }
        worlds.push_back(std::move(world));
    }
    std::ranges::sort(worlds, [](const World& a, const World& b) { return a.last_played != b.last_played ? a.last_played > b.last_played : a.name < b.name; });
    return worlds;
}

fs::path data_folder(std::string_view game) {
    // The rule of the desktops: a path that is not absolute is ignored.
    if (const char* data = std::getenv("XDG_DATA_HOME"); data != nullptr && data[0] == '/') {
        return fs::path(data) / game;
    }
    const char* home = std::getenv("HOME");
    if (home == nullptr || home[0] != '/') {
        throw std::runtime_error("cannot tell where to save: HOME is not set");
    }
    return fs::path(home) / ".local/share" / game;
}

}  // namespace engine
