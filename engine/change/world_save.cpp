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
//                        i32 x, i32 z, u32 number of names, each name as u16 length and text, u32 number of sections, and for each
//                        i32 x3 place in sections, u32 length, its bytes as in section.cpp; or length 0 and u16 number of the name
//                        that fills it. In such a section the number 0xffff means that the cell is as in the region file.
//   kept/NAME            what the game wants to keep
// All of them are sealed files, see base/sealed_file.hpp.

namespace engine {

namespace {

namespace fs = std::filesystem;

constexpr std::uint32_t kVersion = 1;
constexpr double kSaveEvery = 3;  // seconds
constexpr std::string_view kWorldFile = "VOXW", kChangesFile = "VOXC", kKeptFile = "VOXK";
constexpr CellId kAsBefore = kUnknown;

struct Difference {
    PackedSection packed{kAsBefore};
    std::vector<std::pair<std::uint16_t, CellId>> since;  // what was changed since then, in order
};
using Sections = std::map<Int3, Difference>;
using PackedSections = std::vector<std::pair<Int3, PackedSection>>;  // by rising place

PackedSection merged(const Difference& difference) {
    if (difference.since.empty()) {
        return difference.packed;
    }
    thread_local Cells cells;
    difference.packed.unpack(cells);
    for (const auto& [index, id] : difference.since) {
        cells[index] = id;
    }
    return PackedSection::pack(cells);
}

Bytes to_bytes(int x, int z, const PackedSections& sections, const Names& names) {
    // Only the names that occur, so that a small change makes a small file.
    std::map<CellId, CellId> numbers;
    ByteWriter list;
    for (const auto& [place, section] : sections) {
        for (const CellId id : section.kinds()) {
            if (id != kAsBefore && numbers.try_emplace(id, static_cast<CellId>(numbers.size())).second) {
                list.text(names.name(id));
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
    out.number(static_cast<std::uint32_t>(numbers.size()));
    out.bytes(list.view());
    out.number(static_cast<std::uint32_t>(sections.size()));
    for (const auto& [place, section] : sections) {
        const PackedSection written = section.renumbered(new_ids);
        out.signed_number(place.x);
        out.signed_number(place.y);
        out.signed_number(place.z);
        out.number(static_cast<std::uint32_t>(written.bytes().size()));
        if (written.same_everywhere()) {
            out.number(written.everywhere());
        } else {
            out.bytes(written.bytes());
        }
    }
    return out.take();
}

Sections from_bytes(ByteView bytes, int x, int z, int region_sections, Names& names) {
    ByteReader in(bytes);
    if (in.signed_number() != x || in.signed_number() != z) {
        throw std::runtime_error("it belongs to another region");
    }
    std::vector<CellId> own;
    for (auto left = in.number<std::uint32_t>(); left > 0; --left) {
        own.push_back(names.number(in.text()));
    }
    Sections sections;
    for (auto left = in.number<std::uint32_t>(); left > 0; --left) {
        Int3 place;
        place.x = in.signed_number();
        place.y = in.signed_number();
        place.z = in.signed_number();
        const auto length = in.number<std::uint32_t>();
        PackedSection section;
        if (length == 0) {
            const auto id = in.number<std::uint16_t>();
            if (id >= own.size() && id != kAsBefore) {
                throw std::runtime_error("it uses a number without a name");
            }
            section = PackedSection(id);
        } else {
            const ByteView raw = in.bytes(length);
            section = PackedSection::from_bytes(Bytes(raw.begin(), raw.end()), own.size());
        }
        if (floor_div(place.x, region_sections) != x || floor_div(place.z, region_sections) != z) {
            throw std::runtime_error("it holds cells of another region");
        }
        sections[place].packed = section.renumbered(own);
    }
    return sections;
}

// Puts the changed cells into a region, whose names may be in another order.
void put_into(Region& region, const PackedSections& sections, const Names& names) {
    if (sections.empty()) {
        return;
    }
    // Someone may have built higher than the region was.
    const Box3 old = region.box();
    int top = old.low.y + old.count.y;
    for (const auto& [place, section] : sections) {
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
    thread_local Cells changed, cells;
    for (const auto& [place, section] : sections) {
        if (!box.contains(place)) {
            continue;  // the region file was made anew, and reaches less deep now
        }
        PackedSection& to = region.sections[box.index(place)];
        section.unpack(changed);
        to.unpack(cells);
        for (std::size_t i = 0; i < kSectionCells; ++i) {
            if (changed[i] != kAsBefore) {
                cells[i] = in_region(changed[i]);
            }
        }
        to = PackedSection::pack(cells);
    }
    // The words on a sign go with the sign.
    std::erase_if(region.notes, [&](const Note& note) {
        const Int3 place = floor_div(note.at, kSectionEdge), in = note.at - place * kSectionEdge;
        const auto found = std::ranges::lower_bound(sections, place, {}, [](const auto& entry) { return entry.first; });
        return found != sections.end() && found->first == place && SectionReader(found->second).at(cell_index(in.x, in.y, in.z)) != kAsBefore;
    });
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
    std::mutex one_merges;  // see sections_of()

    ~Shared() {
        if (lock >= 0) {
            ::close(lock);  // and with it the lock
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
                    region.sections = from_bytes(file->content, x, z, region_sections, names);
                } catch (const std::exception& error) {
                    throw std::runtime_error(path.string() + " cannot be used: " + error.what());
                }
            }
        }
        const std::scoped_lock hold(mutex);
        regions.try_emplace({x, z}, std::move(region));
    }

    // The differences of a region, packed. The packing is done without holding up those who change the world.
    PackedSections sections_of(int x, int z) {
        const std::scoped_lock alone(one_merges);
        std::vector<std::pair<Int3, Difference>> copies;
        {
            const std::scoped_lock hold(mutex);
            const Sections& sections = regions.at({x, z}).sections;
            copies.assign(sections.begin(), sections.end());
        }
        PackedSections out;
        out.reserve(copies.size());
        for (const auto& [place, difference] : copies) {
            out.emplace_back(place, merged(difference));
        }
        const std::scoped_lock hold(mutex);
        Sections& sections = regions.at({x, z}).sections;
        for (std::size_t i = 0; i < copies.size(); ++i) {
            // Meanwhile more may have been added, but only at the end.
            Difference& now = sections.at(copies[i].first);
            now.packed = out[i].second;
            now.since.erase(now.since.begin(), now.since.begin() + static_cast<std::ptrdiff_t>(copies[i].second.since.size()));
        }
        return out;
    }

    std::string save() {
        const std::scoped_lock alone(one_saves);
        std::string wrong;
        const auto attempt = [&](auto& things, auto write) {
            std::vector<typename std::remove_reference_t<decltype(things)>::key_type> keys;
            {
                // Marked as saved before it is read: what is changed meanwhile is unsaved again.
                const std::scoped_lock hold(mutex);
                for (auto& [key, thing] : things) {
                    if (std::exchange(thing.unsaved, false)) {
                        keys.push_back(key);
                    }
                }
            }
            for (const auto& key : keys) {
                try {
                    write(key);
                } catch (const std::exception& error) {
                    wrong += (wrong.empty() ? "" : "\n") + std::string(error.what());
                    const std::scoped_lock hold(mutex);
                    things.at(key).unsaved = true;
                }
            }
        };
        attempt(regions, [&](const std::pair<int, int>& key) {
            write_sealed(file_of(key.first, key.second), kChangesFile, kVersion, to_bytes(key.first, key.second, sections_of(key.first, key.second), names));
        });
        attempt(kept, [&](const std::string& name) {
            Bytes what;
            {
                const std::scoped_lock hold(mutex);
                what = kept.at(name).what.value();
            }
            write_sealed(folder / "kept" / name, kKeptFile, kVersion, what);
        });
        return wrong;
    }

    bool has_unsaved() const {
        const auto unsaved = [](const auto& entry) { return entry.second.unsaved; };
        return std::ranges::any_of(regions, unsaved) || std::ranges::any_of(kept, unsaved);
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
    const fs::path world = shared_->folder / "world";
    if (const auto file = read_sealed(world, kWorldFile, kVersion); file && !file->problem.empty()) {
        shared_->add_problem(file->problem);
    }
    write_sealed(world, kWorldFile, kVersion, {});
}

WorldSave::~WorldSave() {
    std::unique_lock hold(shared_->mutex);
    shared_->saved.wait(hold, [this] { return !shared_->saving; });
}

void WorldSave::apply_to(int x, int z, Region& region) {
    shared_->read(x, z);
    put_into(region, shared_->sections_of(x, z), shared_->names);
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
            const auto id = std::size_t{done[i].after};
            for (std::size_t next = shared_->own_number.size(); next <= id; ++next) {
                shared_->own_number.push_back(shared_->names.number(names.name(static_cast<CellId>(next))));
            }
            const Int3 cell = done[i].cell, place = floor_div(cell, kSectionEdge), in = cell - place * kSectionEdge;
            region.sections[place].since.emplace_back(static_cast<std::uint16_t>(cell_index(in.x, in.y, in.z)), shared_->own_number[id]);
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

std::string WorldSave::save() { return shared_->save(); }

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
    }
    since_save_ = 0;
    errands.send([shared = shared_] {
        std::string wrong;
        try {
            wrong = shared->save();
        } catch (const std::exception& error) {
            wrong = error.what();
        }
        if (!wrong.empty()) {
            shared->add_problem(std::move(wrong));
        }
        const std::scoped_lock hold(shared->mutex);
        shared->saving = false;
        shared->saved.notify_all();
    });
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
