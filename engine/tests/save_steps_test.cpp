// A save is ended by force at each single step: before every call that changes something on the disk, and in the middle of every
// write. Then the next start, which has to finish or drop that save, is ended at each of its steps as well, and the one after
// that too. Whatever comes of it, the save holds the state before or the state after in all its files.
//
// The program's own calls to the system are counted for that: this file has functions of the same names, which the linker
// takes instead of the system's. What this cannot show is a power cut, where a disk may have done later steps and not earlier
// ones: against that there is only the order in which things are brought to the disk, and this test checks that order.
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "engine/change/world_save.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
namespace fs = std::filesystem;

namespace {

int steps = 0;                                // so far
int last_step = 0;                            // the program ends before this one; 0: it does not
std::vector<std::string>* journal = nullptr;  // of what is done to the disk

[[noreturn]] void end_by_force() {
    ::kill(::getpid(), SIGKILL);
    ::_exit(1);
}
void step(const std::string& what) {
    if (++steps == last_step) {
        end_by_force();
    }
    if (journal != nullptr) {
        journal->push_back(what);
    }
}
std::string name_of(int file) {
    std::string path(512, '\0');
    const ssize_t length = ::readlink(("/proc/self/fd/" + std::to_string(file)).c_str(), path.data(), path.size());
    path.resize(static_cast<std::size_t>(std::max<ssize_t>(length, 0)));
    return fs::path(path).filename().string();
}
std::string last_of(const char* path) { return fs::path(path).filename().string(); }
long answer(long result) { return result; }  // syscall() has set errno already

}  // namespace

extern "C" {
ssize_t write(int file, const void* bytes, size_t count) {
    if (file > 2) {
        step("begin " + name_of(file));
        if (steps + 1 == last_step) {
            ::syscall(SYS_write, file, bytes, count / 2);
        }
        step("write " + name_of(file));
    }
    return answer(::syscall(SYS_write, file, bytes, count));
}
int fsync(int file) {
    step("sync " + name_of(file));
    return static_cast<int>(answer(::syscall(SYS_fsync, file)));
}
int rename(const char* from, const char* to) noexcept {
    step("rename " + last_of(from) + " " + last_of(to));
    return static_cast<int>(answer(::syscall(SYS_renameat2, AT_FDCWD, from, AT_FDCWD, to, 0)));
}
int link(const char* from, const char* to) noexcept {
    step("link " + last_of(from) + " " + last_of(to));
    return static_cast<int>(answer(::syscall(SYS_linkat, AT_FDCWD, from, AT_FDCWD, to, 0)));
}
int remove(const char* path) noexcept {
    struct stat found{};
    if (::lstat(path, &found) != 0) {
        return -1;
    }
    step("remove " + last_of(path));
    return static_cast<int>(answer(::syscall(SYS_unlinkat, AT_FDCWD, path, S_ISDIR(found.st_mode) ? AT_REMOVEDIR : 0)));
}
}

namespace {

constexpr int kEdge = 64, kRegions = 2;

Region air(int x) {
    Region region;
    region.low = {x * kEdge, 0, 0};
    region.high = {(x + 1) * kEdge, 32, kEdge};
    region.names = {"air"};
    region.sections.resize(region.box().size());
    return region;
}
void save_state(WorldSave& save, const std::string& name) {
    static Names names;  // one for ever, as a world has it
    names.number("air");
    // A bed across the border, and what the player holds afterwards.
    save.note(std::vector<Change>{{{kEdge - 1, 1, 1}, names.number(name)}, {{kEdge, 1, 1}, names.number(name)}}, names);
    save.keep("player", Bytes(name.begin(), name.end()));
    CHECK(save.save().empty());
}
std::string state_of(const fs::path& path) {
    WorldSave save(path, kEdge);
    std::set<std::string> all;
    for (int x = 0; x < kRegions; ++x) {
        Region region = air(x);
        save.apply_to(x, 0, region);
        const Int3 cell{x == 0 ? kEdge - 1 : kEdge, 1, 1};
        const Int3 place = floor_div(cell, 32);
        all.insert(region.names.at(SectionReader(region.sections[region.box().index(place)]).at(cell_index(cell.x & 31, 1, 1))));
    }
    const Bytes player = save.kept("player").value_or(Bytes{'a', 'i', 'r'});
    all.insert(std::string(player.begin(), player.end()));
    const std::vector<std::string> problems = save.take_problems();
    if (all.size() != 1 || !problems.empty()) {
        for (const std::string& one : all) {
            std::println("found {}", one);
        }
        for (const std::string& one : problems) {
            std::println("told {}", one);
        }
        return "a mixture";
    }
    return *all.begin();
}

// Runs it in another program that ends before step `last`. True if it was ended there, false if it came to its end first.
template <typename Action>
bool ended_at(int last, Action action) {
    std::fflush(nullptr);
    const pid_t child = ::fork();
    CHECK(child >= 0);
    if (child == 0) {
        steps = 0;
        last_step = last;
        action();
        ::_exit(0);
    }
    int status = 0;
    CHECK(::waitpid(child, &status, 0) == child);
    CHECK(WIFSIGNALED(status) ? WTERMSIG(status) == SIGKILL : WEXITSTATUS(status) == 0);
    return WIFSIGNALED(status);
}

void test_every_step(const fs::path& folder, const std::string& before) {
    const fs::path first = folder / "first", one = folder / "one", two = folder / "two", three = folder / "three";
    const auto copy = [](const fs::path& from, const fs::path& to) {
        fs::remove_all(to);
        fs::copy(from, to, fs::copy_options::recursive);
    };
    fs::remove_all(first);
    if (before == "air") {
        const WorldSave empty(first, kEdge);
    } else {
        WorldSave save(first, kEdge);
        save_state(save, "older");
        save_state(save, before);
    }
    copy(first, two);
    CHECK(state_of(two) == before);
    const auto start = [](const fs::path& path) { return [&path] { const WorldSave save(path, kEdge); }; };
    int cases = 0, saves = 0, turned = 0;
    bool decided = false;
    for (int i = 1;; ++i) {
        copy(first, one);
        const bool ended = ended_at(i, [&] {
            WorldSave save(one, kEdge);
            save_state(save, "after");
        });
        copy(one, two);
        const std::string found = state_of(two);
        CHECK(found == before || found == "after");
        CHECK(found == "after" || !decided);  // from one step on it is the new one
        turned += found == "after" && !decided ? 1 : 0;
        decided = found == "after";
        ++cases;
        // The next start is ended as well, at each of its steps, and the one after that.
        for (int k = 1;; ++k) {
            copy(one, two);
            const bool again = ended_at(k, start(two));
            for (int m = 1;; ++m) {
                copy(two, three);
                const bool third = ended_at(m, start(three));
                CHECK(state_of(three) == found);
                ++cases;
                if (!third || !again || (i + k + m) % 3 != 0) {  // of the third starts only some, or it takes for ever
                    break;
                }
            }
            if (!again) {
                break;
            }
        }
        // And whoever plays on after it can save.
        copy(one, two);
        {
            WorldSave save(two, kEdge);
            save_state(save, "later");
        }
        CHECK(state_of(two) == "later");
        ++saves;
        if (!ended) {
            break;
        }
    }
    CHECK(decided && turned == 1 && saves > 30);
    std::println("from {}: ended at each of {} steps, {} cases with the starts after it", before, saves - 1, cases);
}

// What a power cut needs: nothing takes its place before its bytes are on the disk, the list not before all it names, and it
// goes only when all of them are in their places on the disk.
void test_order(const fs::path& folder) {
    const fs::path path = folder / "order";
    WorldSave save(path, kEdge);
    save_state(save, "before");
    std::vector<std::string> done;
    journal = &done;
    save_state(save, "after");
    journal = nullptr;
    const auto at = [&](const std::string& what) {
        const auto found = std::ranges::find(done, what);
        if (found == done.end()) {
            std::println("not done: {}", what);
        }
        CHECK(found != done.end());
        return found - done.begin();
    };
    const auto last = [&](const std::string& what) { return static_cast<std::ptrdiff_t>(done.size()) - 1 - (std::ranges::find(done.rbegin(), done.rend(), what) - done.rbegin()); };
    const auto decided = at("rename together.part together");
    CHECK(at("sync together.part") < decided && at("write together.part") < at("sync together.part"));
    for (const std::string file : {"0_0.changes", "1_0.changes", "player"}) {
        const std::string part = file + ".part", directory = file == "player" ? "kept" : "changes";
        CHECK(at("write " + part) < at("sync " + part) && at("sync " + part) < at("sync " + directory) && at("sync " + directory) < at("begin together.part"));
        const auto placed = at("rename " + part + " " + file);
        CHECK(decided < at("sync order") && at("sync order") < placed && placed < last("sync " + directory) && last("sync " + directory) < at("remove together"));
    }
}

// Saves of the programs before there was a list.
void test_old_save(const fs::path& folder) {
    const fs::path path = folder / "old";
    fs::create_directories(path / "changes");
    fs::create_directories(path / "kept");
    const auto put = [&](const char* name, std::string_view hex) {
        std::FILE* const out = std::fopen((path / name).c_str(), "wb");
        CHECK(out != nullptr);
        for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
            CHECK(std::fputc(std::stoi(std::string(hex.substr(i, 2)), nullptr, 16), out) != EOF);
        }
        CHECK(std::fclose(out) == 0);
    };
    put("world", "564f5857010000000000000000000000305f68fb5de5c555");
    put("changes/0_0.changes",
        "564f5843010000004201000000000000f19c4dc9703e04ad000000000000000097081e239f9a48050100000006006265666f7265010000"
        "000100000000000000000000000c01000001080200ffff000000ff00ff00ff00ff003e010000ff00ff00ff00ff00ff00ff00ff00ff00ff"
        "00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00"
        "ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff"
        "00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00"
        "ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff"
        "00ff00ff00ff00ff00bf00000000ffff");
    put("changes/1_0.changes",
        "564f5843010000004201000000000000ca6804b4aa50bf590100000000000000ccad10ff2dcec6140100000006006265666f7265010000"
        "000200000000000000000000000c01000001080200ffff000000ff00ff00ff00ff001f010000ff00ff00ff00ff00ff00ff00ff00ff00ff"
        "00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00"
        "ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff"
        "00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00"
        "ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff"
        "00ff00ff00ff00ff00de00000000ffff");
    put("kept/player", "564f584b010000000600000000000000a5b28d7c5c889b716265666f7265");
    put("changes/0_0.changes.older",
        "564f5843010000004101000000000000fa6cfd0f15419187000000000000000097081e239f9a48050100000005006f6c64657201000000"
        "0100000000000000000000000c01000001080200ffff000000ff00ff00ff00ff003e010000ff00ff00ff00ff00ff00ff00ff00ff00ff00"
        "ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff"
        "00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00"
        "ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff"
        "00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00ff00"
        "ff00ff00ff00ff00bf00000000ffff");
    // The program had been killed while it saved: half a file of the next save lies beside one of them.
    put("changes/0_0.changes.part", "564f5843010000");
    CHECK(state_of(path) == "before");
    WorldSave save(path, kEdge);
    save_state(save, "after");
}

}  // namespace

int main() {
    const fs::path folder = fs::temp_directory_path() / ("save_steps_test_" + std::to_string(::getpid()));
    fs::create_directories(folder);
    test_order(folder);
    test_old_save(folder);
    test_every_step(folder, "air");
    test_every_step(folder, "before");
    fs::remove_all(folder);
    std::println("every step: all good");
}
