// Saving: what was changed comes back, whatever happens to the files: cut off at every length, every byte spoiled, a full disk,
// a program killed in the middle of its work.
#include "engine/change/world_save.hpp"

#include <csignal>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <fstream>
#include <print>
#include <thread>

#include "engine/base/sealed_file.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
namespace fs = std::filesystem;

// Stands in for the system's own in this program, because a disk that cannot read a block cannot be had for a test.
namespace {
struct stat unreadable{};  // the file whose second half gives an error
int read_error = 0;        // which one; 0: none
}  // namespace
extern "C" ssize_t read(int file, void* to, size_t count) {
    struct stat own{};
    if (read_error != 0 && ::fstat(file, &own) == 0 && own.st_dev == unreadable.st_dev && own.st_ino == unreadable.st_ino) {
        const off_t from = ::lseek(file, 0, SEEK_CUR);
        if (from >= own.st_size / 2) {
            errno = read_error;
            return -1;
        }
        count = std::min(count, static_cast<size_t>(own.st_size / 2 - from));
    }
    return ::syscall(SYS_read, file, to, count);
}

namespace {

constexpr int kEdge = 64;  // small regions of two by two sections

const fs::path& folder() {
    static const fs::path path = fs::temp_directory_path() / ("world_save_test_" + std::to_string(::getpid()));
    return path;
}
fs::path fresh_folder(const std::string& name) {
    const fs::path path = folder() / name;
    fs::remove_all(path);
    return path;
}

Bytes bytes_of(const fs::path& path) {
    const InputFile file(path);
    return file.read(0, static_cast<std::size_t>(file.size()));
}
void put(const fs::path& path, ByteView bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    CHECK(out.good());
}
Bytes text(std::string_view words) { return {words.begin(), words.end()}; }

// Stone below 0. Odd regions number their names in another order.
Region sample_region(int x, int z) {
    Region region;
    region.low = {x * kEdge, -16, z * kEdge};
    region.high = {(x + 1) * kEdge, 32, (z + 1) * kEdge};
    const bool odd = (x & 1) != 0;
    region.names = odd ? std::vector<std::string>{"air", "sand", "stone"} : std::vector<std::string>{"air", "stone"};
    Cells ground{};
    std::fill(ground.begin() + cell_index(0, 16, 0), ground.end(), static_cast<CellId>(odd ? 2 : 1));
    const Box3 box = region.box();
    for (std::size_t i = 0; i < box.size(); ++i) {
        region.sections.push_back(box.place(i).y < 0 ? PackedSection::pack(ground) : PackedSection());
    }
    region.notes = {{{x * kEdge + 1, -1, z * kEdge}, text("a sign")}, {{x * kEdge + 2, -1, z * kEdge}, text("another")}};
    return region;
}
std::string name_at(const Region& region, Int3 cell) {
    const Box3 box = region.box();
    const Int3 place = floor_div(cell, 32);
    CHECK(box.contains(place));
    return region.names.at(SectionReader(region.sections[box.index(place)]).at(cell_index(cell.x & 31, cell.y & 31, cell.z & 31)));
}
Region loaded(WorldSave& save, int x, int z) {
    Region region = sample_region(x, z);
    save.apply_to(x, z, region);
    CHECK(region.sections.size() == region.box().size());
    return region;
}

void test_there_and_back() {
    const fs::path path = fresh_folder("world");
    Names names;
    const CellId air = names.number("air"), glass = names.number("glass"), stone = names.number("stone"), lamp = names.number("lamp[lit=true]");
    Dice dice;
    std::map<Int3, std::string> expected;
    for (int round = 0; round < 6; ++round) {
        WorldSave save(path, kEdge);
        CHECK(save.take_problems().empty());
        for (int x = -2; x < 2; ++x) {
            const Region region = loaded(save, x, -1);
            const Region plain = sample_region(x, -1);
            CHECK((region.high.y > 32) == (round > 0));  // someone has built higher
            const Box3 box = region.box();
            for (std::size_t i = 0; i < box.size(); ++i) {
                for (const Int3 in : {Int3{0, 0, 0}, {31, 31, 31}, {7, 20, 9}}) {
                    const Int3 cell = box.place(i) * 32 + in;
                    const std::string before = plain.box().contains(box.place(i)) ? name_at(plain, cell) : "air";
                    CHECK(name_at(region, cell) == (expected.contains(cell) ? expected[cell] : before));
                }
            }
            for (const auto& [cell, name] : expected) {
                CHECK(floor_div(cell.x, kEdge) != x || name_at(region, cell) == name);
            }
            // The words go with the sign.
            CHECK(region.notes.size() == (round > 0 ? 1 : 2) && region.notes.back() == plain.notes.back());
        }
        std::vector<Change> done;
        for (int x = -2; round == 0 && x < 2; ++x) {
            done.push_back({{x * kEdge + 1, -1, -64}, air});
            done.push_back({{x * kEdge + 5, 200, -3}, lamp});
        }
        for (int i = 0; i < 500; ++i) {
            const CellId id = std::array{air, glass, stone, lamp}[dice.next(4)];
            const Int3 cell{static_cast<int>(dice.next(256)) - 128, static_cast<int>(dice.next(48)) - 16, static_cast<int>(dice.next(64)) - 64};
            if (cell.y != -1) {
                done.push_back({cell, id});
            }
        }
        for (const Change& change : done) {
            expected[change.cell] = names.name(change.after);
        }
        save.note(std::span(done).first(100), names);
        CHECK(round % 2 == 0 || save.save().empty());  // in between too
        save.note(std::span(done).subspan(100), names);
        // Loading again while the changes are not on the disk yet.
        CHECK(name_at(loaded(save, -2, -1), {-128 + 5, 200, -3}) == "lamp[lit=true]");
        CHECK(save.save().empty() && save.save().empty());
    }
    // A single stone makes a file of a few bytes.
    WorldSave save(fresh_folder("small"), kEdge);
    save.note(std::vector<Change>{{{3, 3, 3}, stone}}, names);
    CHECK(save.save().empty() && fs::file_size(folder() / "small/changes/0_0.changes") < 1200);
    CHECK(loaded(save, 0, 0).names == sample_region(0, 0).names && name_at(loaded(save, 1, 0), {70, -1, 3}) == "stone");
}

void test_kept() {
    const fs::path path = fresh_folder("kept");
    {
        WorldSave save(path, kEdge);
        CHECK(!save.kept("player"));
        save.keep("player", text("at the station"));
        CHECK(save.kept("player") == text("at the station") && save.save().empty());
        save.keep("player", text("at the river"));
        CHECK(throws<std::runtime_error>([&] { WorldSave(path, kEdge); }));  // it is open already
        CHECK(throws<std::invalid_argument>([&] { save.keep("../player", {}); }) && throws<std::invalid_argument>([&] { save.kept(""); }));
    }
    CHECK(WorldSave(path, kEdge).kept("player") == text("at the station"));  // the river was never saved
}

// The two last states of a file, and what is read when the newest is spoiled in every possible way.
void test_every_length() {
    const fs::path path = fresh_folder("cut");
    const fs::path file = path / "changes/0_0.changes", older = older_of(file);
    Names names;
    names.number("air");
    const CellId glass = names.number("glass"), lamp = names.number("lamp");
    {
        WorldSave save(path, kEdge);
        save.note(std::vector<Change>{{{3, 3, 3}, glass}}, names);
        CHECK(save.save().empty());
        save.note(std::vector<Change>{{{3, 3, 3}, lamp}, {{4, 3, 3}, lamp}}, names);
        CHECK(save.save().empty());
    }
    const Bytes newest = bytes_of(file), before = bytes_of(older);
    CHECK(newest != before);
    const auto read = [&](const char* expected, bool told) {
        WorldSave save(path, kEdge);
        CHECK(name_at(loaded(save, 0, 0), {3, 3, 3}) == expected);
        CHECK(save.take_problems().empty() == !told && save.take_problems().empty());
    };
    read("lamp", false);
    Dice dice;
    const auto spoil = [&](ByteView bytes) {
        put(file, bytes);
        put(older, before);
        fs::remove(fs::path(file) += ".damaged");  // of the last time
        read("glass", true);
        CHECK(!fs::exists(file) && bytes_of(fs::path(file) += ".damaged").size() == bytes.size());
        // And playing on makes a good file again, without losing the older one.
        CHECK(bytes_of(older) == before);
    };
    for (std::size_t length = 0; length < newest.size(); ++length) {
        spoil(ByteView(newest).first(length));
        Bytes changed = newest;
        changed[length] = static_cast<std::uint8_t>(changed[length] ^ (1U << dice.next(8)));
        spoil(changed);
    }
    Bytes longer = newest;
    longer.push_back(0);
    spoil(longer);
    // A half-written file beside it, of any length, disturbs nobody.
    put(file, newest);
    for (std::size_t length = 0; length <= newest.size(); length += 7) {
        put(fs::path(file) += ".part", ByteView(newest).first(length));
        read("lamp", false);
    }
    // Between the two new names there is only the older one: it is used.
    fs::remove(file);
    read("glass", false);
    // Both spoiled: the land as it was made, and it is told.
    put(file, ByteView(newest).first(30));
    put(older, ByteView(before).first(40));
    read("air", true);

    // Saved by a newer program: nothing is touched, and the region cannot be used.
    write_sealed(file, "VOXC", 2, ByteView(newest).subspan(24));
    const Bytes from_future = bytes_of(file);
    {
        WorldSave save(path, kEdge);
        Region region = sample_region(0, 0);
        CHECK(throws<NewerVersion>([&] { save.apply_to(0, 0, region); }) && bytes_of(file) == from_future);
    }
    // Whole, but of another region.
    put(path / "changes/1_0.changes", newest);
    WorldSave save(path, kEdge);
    Region region = sample_region(1, 0);
    CHECK(throws<std::runtime_error>([&] { save.apply_to(1, 0, region); }) && fs::exists(path / "changes/1_0.changes"));
}

// The disk says that it cannot read the newest file. On btrfs that is how a spoiled block shows, not by wrong bytes.
void test_read_error() {
    const fs::path path = fresh_folder("unreadable");
    Names names;
    names.number("air");
    const CellId glass = names.number("glass"), lamp = names.number("lamp");
    for (const CellId id : {glass, lamp}) {
        WorldSave save(path, kEdge);
        save.note(std::vector<Change>{{{3, 3, 3}, id}}, names);
        save.keep("player", text(names.name(id)));
        CHECK(save.save().empty());
    }
    const auto fail = [&](const fs::path& file, int error) {
        CHECK(::stat(file.c_str(), &unreadable) == 0);
        read_error = error;
    };
    const fs::path file = path / "changes/0_0.changes", world = path / "world", player = path / "kept/player";
    const Bytes newest = bytes_of(file), older = bytes_of(older_of(file));

    // Another reason: the file is most likely whole, so nothing is touched, and nobody plays on with the older one.
    for (const int error : {EACCES, EMFILE, ENOMEM}) {
        fail(file, error);
        WorldSave save(path, kEdge);
        Region region = sample_region(0, 0);
        CHECK(throws<std::runtime_error>([&] { save.apply_to(0, 0, region); }));
        read_error = 0;
        CHECK(bytes_of(file) == newest && bytes_of(older_of(file)) == older && !fs::exists(fs::path(file) += ".damaged"));
    }
    {
        fail(file, EIO);
        WorldSave save(path, kEdge);
        CHECK(name_at(loaded(save, 0, 0), {3, 3, 3}) == "glass");
        const std::vector<std::string> problems = save.take_problems();
        CHECK(problems.size() == 1 && problems[0].contains("0_0.changes") && problems[0].contains("an older save was used"));
        // The file is kept as it is, and what is saved now does not push out the good one.
        read_error = 0;
        CHECK(!fs::exists(file) && bytes_of(fs::path(file) += ".damaged") == newest && bytes_of(older_of(file)) == older);
        save.note(std::vector<Change>{{{4, 3, 3}, lamp}}, names);
        CHECK(save.save().empty() && bytes_of(older_of(file)) == older);
        fail(player, EIO);
        CHECK(save.kept("player") == text("glass") && save.take_problems().size() == 1);
        // The next one that is spoiled does not take the place of the first.
        save.note(std::vector<Change>{{{5, 3, 3}, lamp}}, names);
        read_error = 0;
        CHECK(save.save().empty());
    }
    fail(file, EIO);
    {
        WorldSave save(path, kEdge);
        CHECK(name_at(loaded(save, 0, 0), {4, 3, 3}) == "lamp");
    }
    read_error = 0;
    CHECK(bytes_of(fs::path(file) += ".damaged") == newest && fs::exists(fs::path(file) += ".damaged2"));
    fail(world, EIO);  // without this one nothing could be opened
    { WorldSave save(path, kEdge); }
    read_error = 0;
    CHECK(fs::exists(world) && fs::exists(fs::path(world) += ".damaged"));
}

// The frame asks which changes do not fit while a large save is put together beside it: it must not wait for that.
void test_misfits_beside_a_save() {
    using Clock = std::chrono::steady_clock;
    const fs::path path = fresh_folder("large");
    Names names;
    names.number("air");
    const CellId glass = names.number("glass");
    WorldSave save(path, 512);
    std::vector<Change> all;
    for (int y = 0; y < 8; ++y) {
        for (int z = 0; z < 16; ++z) {
            for (int x = 0; x < 16; ++x) {
                all.push_back({{x * 32, y * 32, z * 32}, glass});
            }
        }
    }
    double best = 1;  // the longest wait as a share of the save; the best of some tries, since a busy computer stops anyone at times
    for (int i = 0; i < 6 && best > 0.1; ++i) {
        save.note(all, names);
        std::atomic<bool> done = false;
        Clock::duration took{}, longest{};
        std::jthread beside([&] {
            const auto begin = Clock::now();
            CHECK(save.save().empty());
            took = Clock::now() - begin;
            done = true;
        });
        while (!done) {
            const auto begin = Clock::now();
            CHECK(save.misfits().empty());
            longest = std::max(longest, Clock::now() - begin);
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        beside.join();
        best = std::min(best, std::chrono::duration<double>(longest) / std::chrono::duration<double>(took));
    }
    std::println("misfits() waits for {:.1f} % of a save at most", best * 100);
    CHECK(best < 0.25);
}

// The disk is full after any number of bytes.
void test_full_disk() {
    const fs::path path = fresh_folder("full");
    Names names;
    names.number("air");
    const CellId glass = names.number("glass"), lamp = names.number("lamp");
    WorldSave save(path, kEdge);
    save.note(std::vector<Change>{{{3, 3, 3}, glass}}, names);
    CHECK(save.save().empty());
    const fs::path file = path / "changes/0_0.changes";
    const Bytes good = bytes_of(file);
    save.note(std::vector<Change>{{{3, 3, 3}, lamp}}, names);
    rlimit old{};
    CHECK(::getrlimit(RLIMIT_FSIZE, &old) == 0);
    std::signal(SIGXFSZ, SIG_IGN);
    for (rlim_t most = 0; most + 10 < good.size(); most += 5) {
        const rlimit little{most, old.rlim_max};
        CHECK(::setrlimit(RLIMIT_FSIZE, &little) == 0);
        const std::string wrong = save.save();
        CHECK(::setrlimit(RLIMIT_FSIZE, &old) == 0);
        CHECK(wrong.contains("cannot write") && bytes_of(file) == good && !fs::exists(fs::path(file) += ".part"));
    }
    CHECK(save.save().empty() && bytes_of(file) != good);  // it was not forgotten

    // The errand tells it to the player, once, and tries again.
    Errands errands(0);
    save.note(std::vector<Change>{{{3, 3, 3}, glass}}, names);
    fs::rename(path / "changes", path / "elsewhere");
    save.update(1, errands);
    CHECK(!errands.run_one());
    save.update(5, errands);
    CHECK(errands.run_one() && save.take_problems().size() == 1 && save.take_problems().empty());
    fs::rename(path / "elsewhere", path / "changes");
    save.update(5, errands);
    CHECK(errands.run_one() && save.take_problems().empty());
    save.update(5, errands);
    CHECK(!errands.run_one());  // nothing new
}

// A folder in which nothing may be written: it is told, nothing is lost, and once it is allowed again everything is saved.
void test_read_only_folder() {
    if (::geteuid() == 0) {
        std::println("the read-only folder is left out: an administrator may write everywhere");
        return;
    }
    const auto allow = [](const fs::path& path, bool writing) { fs::permissions(path, writing ? fs::perms::owner_all : fs::perms::owner_read | fs::perms::owner_exec); };
    const auto told = [](const fs::path& path) {
        try {
            const WorldSave save(path, kEdge);
        } catch (const std::runtime_error& error) {
            return std::string(error.what());
        }
        return std::string();
    };
    const fs::path path = fresh_folder("read only");
    Names names;
    names.number("air");
    const CellId glass = names.number("glass"), lamp = names.number("lamp");
    {
        WorldSave save(path, kEdge);
        save.note(std::vector<Change>{{{3, 3, 3}, glass}}, names);
        CHECK(save.save().empty());
        const Bytes good = bytes_of(path / "changes/0_0.changes");
        save.note(std::vector<Change>{{{3, 3, 3}, lamp}}, names);
        save.keep("player", text("at the river"));
        for (const auto& [closed, file] : {std::pair{"changes", "0_0.changes"}, {"kept", "player"}}) {
            allow(path / closed, false);
            const std::string wrong = save.save();
            CHECK(wrong.contains(file) && wrong.contains("Permission denied"));
            // What belongs together: the other one, which could have been written, stays the old one too.
            CHECK(bytes_of(path / "changes/0_0.changes") == good && !fs::exists(path / "kept/player"));
            allow(path / closed, true);
            CHECK(!fs::exists(path / "changes/0_0.changes.part") && !fs::exists(path / "kept/player.part") && !fs::exists(path / "together"));
        }
        CHECK(save.save().empty() && bytes_of(path / "changes/0_0.changes") != good && fs::exists(path / "kept/player"));
    }
    // An old world, and a new one, where nothing may be written: each says so at the start instead of losing the work later.
    allow(path, false);
    CHECK(told(path).contains("Permission denied") && told(path / "new").contains("Permission denied"));
    allow(path, true);
    CHECK(told(path).empty());
    WorldSave save(path, kEdge);
    CHECK(name_at(loaded(save, 0, 0), {3, 3, 3}) == "lamp");
}

// A program that saves again and again is killed, at any moment. What it had said to be saved is there.
void test_killed() {
    const fs::path path = fresh_folder("killed");
    Names names;
    names.number("air");
    constexpr int kMostSaves = 20'000;  // more than a fast computer makes in all the rounds together
    std::vector<CellId> numbers;
    for (int i = 0; i < kMostSaves; ++i) {
        numbers.push_back(names.number("number " + std::to_string(i)));
    }
    Dice dice;
    int at_least = 0;
    for (int round = 0; round < 25; ++round) {
        int ends[2];
        CHECK(::pipe(ends) == 0);
        const pid_t child = ::fork();
        CHECK(child >= 0);
        if (child == 0) {
            WorldSave save(path, kEdge);
            Region region = sample_region(0, 0);
            save.apply_to(0, 0, region);
            for (int i = at_least + 1; i < kMostSaves; ++i) {
                std::vector<Change> done;
                for (int x = 0; x < 40; ++x) {
                    done.push_back({{x, 3, 3}, numbers[static_cast<std::size_t>(i)]});
                }
                save.note(done, names);
                if (!save.save().empty() || ::write(ends[1], &i, sizeof i) != sizeof i) {
                    ::_exit(1);
                }
            }
            ::_exit(0);
        }
        ::close(ends[1]);
        // Not before it has saved once: on a busy computer that can take long.
        int said = 0;
        CHECK(::read(ends[0], &said, sizeof said) == sizeof said);
        at_least = said;
        std::this_thread::sleep_for(std::chrono::microseconds(dice.next(12000)));
        ::kill(child, SIGKILL);
        while (::read(ends[0], &said, sizeof said) == sizeof said) {
            at_least = said;
        }
        ::close(ends[0]);
        int status = 0;
        CHECK(::waitpid(child, &status, 0) == child);
        WorldSave save(path, kEdge);
        const Region region = loaded(save, 0, 0);
        CHECK(save.take_problems().empty());
        const std::string name = name_at(region, {0, 3, 3});
        for (int x = 0; x < 40; ++x) {
            CHECK(name_at(region, {x, 3, 3}) == name);  // one save, whole
        }
        const int found = name == "air" ? 0 : std::stoi(name.substr(7));
        CHECK(found == at_least || found == at_least + 1);
        at_least = found;
    }
    CHECK(at_least >= 25);  // each time at least one more
}

// Files that belong together, when the program ends at each point between two of its steps, and with a list that is damaged.
void test_together() {
    const fs::path path = fresh_folder("together");
    fs::create_directories(path / "a");
    const fs::path list = path / "list", one = path / "a/one", two = path / "two";
    const auto files = [&](std::string_view words) { return std::vector<SealedFile>{{one, "TEST", 1, text(words)}, {two, "TEST", 1, text(words)}}; };
    const auto now = [&](const fs::path& file) {
        const auto found = read_sealed(file, "TEST", 1);
        return found ? std::string(found->content.begin(), found->content.end()) : "none";
    };
    const fs::path witness = path / "witness";
    write_sealed(witness, "TEST", 1, text("nobody else"));
    CHECK(finish_together(list).empty());  // nothing to do
    write_sealed_together(list, witness, files("old"));
    CHECK(now(one) == "old" && now(two) == "old" && !fs::exists(list) && !fs::exists(older_of(list)));

    // The state before, the parts and the list of a second time, as they are when the matter is just decided. A folder in the
    // place of the older file stops it there.
    write_sealed_together(list, witness, files("mid"));
    fs::remove(older_of(one));
    fs::create_directory(older_of(one));
    CHECK(throws<std::runtime_error>([&] { write_sealed_together(list, witness, files("new")); }));
    CHECK(fs::exists(list) && fs::exists(path / "a/one.part") && fs::exists(path / "two.part"));
    fs::remove(older_of(one));
    const fs::path decided = folder() / "decided";
    const auto again = [&] {
        fs::remove_all(path);
        fs::copy(decided, path, fs::copy_options::recursive);
    };
    fs::remove_all(decided);
    fs::copy(path, decided, fs::copy_options::recursive);

    finish_together(list);
    CHECK(now(one) == "new" && now(two) == "new" && !fs::exists(list) && !fs::exists(path / "two.part"));
    again();  // one of them had taken its place
    fs::rename(path / "a/one.part", one);
    finish_together(list);
    CHECK(now(one) == "new" && now(two) == "new");
    again();  // all had, but the list was still there, and the next save had begun to write
    finish_together(list);
    fs::copy_file(decided / "list", list);
    put(path / "two.part", text("half a file"));
    CHECK(finish_together(list).empty());
    CHECK(now(one) == "new" && now(two) == "new" && !fs::exists(list));
    again();  // the next save finishes what this one had begun
    write_sealed_together(list, witness, files("next"));
    CHECK(now(one) == "next" && now(two) == "next");
    again();  // the file that is replaced, and the witness, are spoiled: that stops nobody
    put(two, text("nonsense"));
    put(witness, text("nonsense"));
    CHECK(finish_together(list).empty() && now(one) == "new" && now(two) == "new");
    // The list cut off, or with any byte spoiled: nothing is put anywhere, and it is told.
    const Bytes good = bytes_of(decided / "list");
    for (std::size_t i = 0; i < good.size(); ++i) {
        again();
        put(list, ByteView(good).first(i));
        CHECK(finish_together(list).contains("only in part") && now(one) == "mid" && now(two) == "mid");
        again();
        Bytes spoiled = good;
        spoiled[i] ^= 0x10;
        put(list, spoiled);
        CHECK(finish_together(list).contains("only in part") && now(one) == "mid" && now(two) == "mid");
        write_sealed_together(list, witness, files("next"));  // and it stands in nobody's way
        CHECK(now(one) == "next" && now(two) == "next");
    }
}

// The player leaves while an errand has not come to saving yet: it must not put its older copy over the newer one.
void test_waiting_errand() {
    const fs::path path = fresh_folder("waiting");
    Names names;
    names.number("air");
    const CellId glass = names.number("glass"), lamp = names.number("lamp");
    WorldSave save(path, kEdge);
    Errands errands(0);
    save.note(std::vector<Change>{{{3, 3, 3}, glass}, {{70, 3, 3}, glass}}, names);
    save.update(1000, errands);
    save.note(std::vector<Change>{{{3, 3, 3}, lamp}}, names);
    CHECK(save.save().empty());
    const Bytes first = bytes_of(path / "changes/0_0.changes");
    CHECK(fs::exists(path / "changes/1_0.changes"));  // though nothing was new there since the errand was sent
    CHECK(errands.run_one() && bytes_of(path / "changes/0_0.changes") == first);
    CHECK(name_at(loaded(save, 0, 0), {3, 3, 3}) == "lamp");
}

// The region files are made anew from another map. What still fits is there; the rest is listed and never lost.
void test_other_land() {
    const fs::path path = fresh_folder("other land");
    Names names;
    const CellId air = names.number("air"), glass = names.number("glass"), stone = names.number("stone"), door = names.number("door");
    const Int3 wall{5, 3, 5}, cellar{5, -3, 5}, roof{5, 20, 5};
    // The new land is a metre higher where the house stands, and it has names of its own.
    const auto new_region = [&] {
        Region region = sample_region(0, 0);
        region.names = {"air", "mud", "stone"};
        const Box3 box = region.box();
        for (std::size_t i = 0; i < box.size(); ++i) {
            Cells cells;
            region.sections[i].unpack(cells);
            std::ranges::replace(cells, CellId{1}, CellId{2});
            for (int x = 0; x < 32; ++x) {
                for (int y = 0; y < 32; ++y) {
                    const int height = box.place(i).y * 32 + y;
                    if (height >= -8 && height < 5) {
                        cells[cell_index(x, y, 5)] = 1;
                    }
                }
            }
            region.sections[i] = PackedSection::pack(cells);
        }
        return region;
    };
    {
        WorldSave save(path, kEdge);
        CHECK(name_at(loaded(save, 0, 0), wall) == "air");
        // The wall was changed twice: what counts is what the land had, not the stone in between.
        save.note(std::vector<Change>{{wall, stone, air}, {wall, glass, stone}, {cellar, air, stone}, {roof, door, air}}, names);
        CHECK(save.save().empty());
    }
    const Bytes on_old_land = bytes_of(path / "changes/0_0.changes");
    for (int round = 0; round < 3; ++round) {
        WorldSave save(path, kEdge);
        Region region = new_region();
        save.apply_to(0, 0, region);
        // There is mud where the wall and the cellar were.
        CHECK(name_at(region, roof) == "door" && name_at(region, wall) == "mud" && name_at(region, cellar) == "mud");
        auto misfits = save.misfits();
        CHECK(misfits.size() == 2 && misfits[0].cell == cellar && misfits[0].before == "stone" && misfits[0].after == "air" && misfits[1].cell == wall && misfits[1].before == "air" && misfits[1].after == "glass");
        const auto problems = save.take_problems();
        CHECK(problems.size() == 1 && problems[0].contains("2 changed cells"));
        CHECK(save.save().empty() && (round > 0 || bytes_of(path / "changes/0_0.changes") == on_old_land));  // looking changes nothing
        if (round == 0) {
            // Playing on on the new land, elsewhere.
            save.note(std::vector<Change>{{{9, 4, 5}, stone, names.number("mud")}}, names);
            CHECK(save.save().empty());
        } else if (round == 1) {
            // The old map comes back: now the old changes fit again, and the one made on mud does not.
            const Region old = loaded(save, 0, 0);
            CHECK(name_at(old, wall) == "glass" && name_at(old, cellar) == "air" && name_at(old, roof) == "door" && name_at(old, {9, 4, 5}) == "air");
            misfits = save.misfits();
            CHECK(misfits.size() == 1 && misfits[0].before == "mud");
        } else {
            // Someone builds where a change did not fit: that settles it.
            save.note(std::vector<Change>{{wall, door, names.number("mud")}}, names);
            CHECK(save.misfits().size() == 1 && save.save().empty() && save.misfits().size() == 1);
            Region again = new_region();
            save.apply_to(0, 0, again);
            CHECK(name_at(again, wall) == "door" && name_at(again, {9, 4, 5}) == "stone" && save.misfits().size() == 1);
        }
    }
    // The land has lost its lowest section: what was changed there waits as well.
    WorldSave save(path, kEdge);
    Region flat = sample_region(0, 0);
    flat.low.y = 0;
    flat.sections.assign(flat.box().size(), PackedSection());
    flat.notes.clear();
    save.apply_to(0, 0, flat);
    CHECK(std::ranges::any_of(save.misfits(), [&](const WorldSave::Misfit& misfit) { return misfit.cell == cellar; }) && name_at(flat, roof) == "door");
}

// A second program opens a save that is being played: it is refused, and the first one's work is untouched.
void test_two_programs() {
    const fs::path path = fresh_folder("two");
    const auto other_program_opens = [&] {
        const pid_t child = ::fork();
        CHECK(child >= 0);
        if (child == 0) {
            try {
                WorldSave second(path, kEdge);
                ::_exit(0);
            } catch (const std::runtime_error& error) {
                ::_exit(std::string_view(error.what()).contains("already being played") ? 3 : 4);
            }
        }
        int status = 0;
        CHECK(::waitpid(child, &status, 0) == child && WIFEXITED(status));
        return WEXITSTATUS(status);
    };
    {
        WorldSave first(path, kEdge);
        first.keep("player", text("here"));
        CHECK(first.save().empty() && other_program_opens() == 3 && first.kept("player") == text("here"));
    }
    CHECK(other_program_opens() == 0);  // closed: free again
}

void test_worlds() {
    const SavedWorlds worlds(fresh_folder("worlds"));
    CHECK(worlds.list().empty() && !worlds.exists("My town"));
    for (const char* bad : {"", " a", "a ", "../a", "a/b", ".", "a.b", "\xc3\xa4", "123456789012345678901234567890123"}) {
        CHECK(!SavedWorlds::is_good_name(bad) && !worlds.exists(bad) && throws<std::invalid_argument>([&] { worlds.folder_of(bad); }));
    }
    CHECK(SavedWorlds::is_good_name("12345678901234567890123456789012") && SavedWorlds::is_good_name("My town-2"));
    for (const char* name : {"My town", "b", "c"}) {
        WorldSave(worlds.folder_of(name), kEdge);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    fs::create_directories(folder() / "worlds/not a world");
    {
        WorldSave save(worlds.folder_of("b"), kEdge);
        save.keep("player", text("here"));
        CHECK(save.save().empty());
    }
    const auto list = worlds.list();
    CHECK(list.size() == 3 && list[0].name == "b" && list[1].name == "c" && list[2].name == "My town" && worlds.exists("My town"));

    ::setenv("XDG_DATA_HOME", "/somewhere", 1);
    CHECK(data_folder("game") == "/somewhere/game");
    ::setenv("XDG_DATA_HOME", "not/absolute", 1);
    ::setenv("HOME", "/home/me", 1);
    CHECK(data_folder("game") == "/home/me/.local/share/game");
    CHECK(throws<std::runtime_error>([] { WorldSave("/proc/no/such/place", kEdge); }));
}

// The game drops errands that have not begun when a world is left. A save among them must not be waited for: nobody would do it.
void test_dropped_errand() {
    const fs::path at = fresh_folder("dropped");
    {
        WorldSave save(at, kEdge);
        Names names;
        names.number("air");
        const CellId glass = names.number("glass");
        save.note(std::vector<Change>{{{1, 2, 3}, glass}}, names);
        {
            Errands dropped(0);
            save.update(5, dropped);
        }
        Errands errands(0);
        save.update(5, errands);
        CHECK(errands.run_one());  // it is asked for again, since it was not done
        save.note(std::vector<Change>{{{4, 2, 3}, glass}}, names);
        Errands also_dropped(0);
        save.update(5, also_dropped);
    }  // the save goes last, and has nothing to wait for
    WorldSave again(at, kEdge);
    CHECK(name_at(loaded(again, 0, 0), {1, 2, 3}) == "glass");
}

// Someone changes the world while an errand saves it and another loads it again.
void test_threads() {
    WorldSave save(fresh_folder("threads"), kEdge);
    Names names;
    names.number("air");
    const CellId glass = names.number("glass");
    Errands errands(3);
    for (int i = 0; i < 400; ++i) {
        save.note(std::vector<Change>{{{i % 64, i / 64, 5}, glass}, {{i % 64 + 64, i / 64, 5}, glass}}, names);
        save.update(5, errands);
        errands.send([&save] { loaded(save, 1, 0); });
    }
    CHECK(save.save().empty());
    const Region region = loaded(save, 0, 0);
    for (int i = 0; i < 400; ++i) {
        CHECK(name_at(region, {i % 64, i / 64, 5}) == "glass");
    }
}

}  // namespace

int main() {
    test_there_and_back();
    test_kept();
    test_every_length();
    test_misfits_beside_a_save();
    test_read_error();
    test_full_disk();
    test_read_only_folder();
    test_killed();
    test_together();
    test_waiting_errand();
    test_other_land();
    test_two_programs();
    test_worlds();
    test_dropped_errand();
    test_threads();
    fs::remove_all(folder());
    std::println("saving: all good");
}
