// A game is ended by force a thousand times while it saves, at random moments. After each the save must open and hold the state
// before or the state after: all its files of the same moment, never a mixture.
//
// SIGKILL leaves what the system has already been given, so this says nothing of a power cut: for that the files are brought
// to the disk in the right order, which no test here can prove.
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <print>
#include <thread>

#include "engine/change/world_save.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
namespace fs = std::filesystem;

namespace {

constexpr int kEdge = 64, kRegions = 3, kMost = 60000;

Region air(int x) {
    Region region;
    region.low = {x * kEdge, 0, 0};
    region.high = {(x + 1) * kEdge, 32, kEdge};
    region.names = {"air"};
    region.sections.resize(region.box().size());
    return region;
}
Bytes text(const std::string& words) { return {words.begin(), words.end()}; }

struct Found {
    int number = 0;
    bool mixed = false;
};
// What the save says, everywhere it says something.
Found look(const fs::path& path) {
    WorldSave save(path, kEdge);
    std::vector<int> all;
    for (int x = 0; x < kRegions; ++x) {
        Region region = air(x);
        save.apply_to(x, 0, region);
        const SectionReader section(region.sections[0]);
        for (int i = 0; i < 32; i += 5) {
            const std::string& name = region.names.at(section.at(cell_index(i, 3, 3)));
            all.push_back(name == "air" ? 0 : std::stoi(name.substr(1)));
        }
    }
    const std::optional<Bytes> hands = save.kept("hands");
    all.push_back(hands ? std::stoi(std::string(hands->begin(), hands->end())) : 0);
    for (const std::string& problem : save.take_problems()) {
        std::println("{}", problem);
        std::exit(1);
    }
    return {all.back(), std::ranges::any_of(all, [&](int one) { return one != all.back(); })};
}

// The game. Each number is put everywhere in one step. `said` learns of each save that is finished.
[[noreturn]] void play(const fs::path& path, int from, bool beside, int said) {
    WorldSave save(path, kEdge);
    for (int x = 0; x < kRegions; ++x) {
        Region region = air(x);
        save.apply_to(x, 0, region);
    }
    Names names;
    names.number("air");
    const auto change = [&](int number) {
        const CellId id = names.number("n" + std::to_string(number));
        std::vector<Change> done;
        for (int x = 0; x < kRegions; ++x) {
            for (int i = 0; i < 32; i += 5) {
                done.push_back({{x * kEdge + i, 3, 3}, id});
            }
        }
        save.note(done, names);
        save.keep("hands", text(std::to_string(number)));
    };
    const auto say = [&](int number) {
        if (::write(said, &number, sizeof number) != sizeof number) {
            ::_exit(1);
        }
    };
    if (!beside) {
        for (int i = from + 1; i < kMost; ++i) {
            change(i);
            if (!save.save().empty()) {
                ::_exit(1);
            }
            say(i);
        }
    } else {  // as in the game: an errand saves while the steps go on
        Errands errands(1);
        for (int i = from + 1; i < kMost; ++i) {
            change(i);
            save.update(1000, errands);
            if (i % 64 == 0) {
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
            if (i == from + 1) {
                say(from);  // it has begun, no more
            }
        }
    }
    ::_exit(0);
}

}  // namespace

int main(int argc, char** argv) {
    const int times = argc > 1 ? std::atoi(argv[1]) : 1000;
    const fs::path path = fs::temp_directory_path() / ("killed_save_test_" + std::to_string(::getpid()));
    const auto begin = std::chrono::steady_clock::now();
    // An end within the time of a few saves, however long one takes on this computer.
    std::uint32_t microseconds = 0;
    {
        constexpr int kTries = 10;
        int ends[2];
        CHECK(::pipe(ends) == 0);
        const pid_t child = ::fork();
        CHECK(child >= 0);
        if (child == 0) {
            play(path, 0, false, ends[1]);
        }
        ::close(ends[1]);
        int said = 0;
        CHECK(::read(ends[0], &said, sizeof said) == sizeof said);
        const auto first = std::chrono::steady_clock::now();
        for (int i = 0; i < kTries; ++i) {
            CHECK(::read(ends[0], &said, sizeof said) == sizeof said);
        }
        microseconds = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - first).count() / kTries * 4);
        microseconds = std::clamp(microseconds, 2000U, 400'000U);
        ::kill(child, SIGKILL);
        CHECK(::waitpid(child, nullptr, 0) == child);
        ::close(ends[0]);
        fs::remove_all(path);
    }
    Dice dice;
    int number = 0, mixed = 0, lost = 0, in_the_middle = 0;
    for (int round = 0; round < times; ++round) {
        const bool beside = round % 2 == 1;
        if (number > kMost / 2) {
            fs::remove_all(path);
            number = 0;
        }
        int ends[2];
        CHECK(::pipe(ends) == 0);
        const pid_t child = ::fork();
        CHECK(child >= 0);
        if (child == 0) {
            ::close(ends[0]);
            play(path, number, beside, ends[1]);
        }
        ::close(ends[1]);
        int said = 0;
        CHECK(::read(ends[0], &said, sizeof said) == sizeof said);  // a busy computer may take long until then
        int at_least = said;
        std::this_thread::sleep_for(std::chrono::microseconds(dice.next(microseconds)));
        ::kill(child, SIGKILL);
        while (::read(ends[0], &said, sizeof said) == sizeof said) {
            at_least = said;
        }
        ::close(ends[0]);
        int status = 0;
        CHECK(::waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
        in_the_middle += std::ranges::any_of(fs::recursive_directory_iterator(path), [](const auto& entry) { return entry.path().extension() == ".part"; }) ? 1 : 0;
        const Found found = look(path);
        mixed += found.mixed ? 1 : 0;
        lost += found.number < at_least || (!beside && found.number > at_least + 1) ? 1 : 0;
        CHECK(!look(path).mixed || found.mixed);
        number = std::max(found.number, at_least);
    }
    fs::remove_all(path);
    std::println("{} forced ends within {:.1f} ms in {:.0f} s, {} of them in the middle of writing: {} mixtures, {} times something that was saved was gone", times, microseconds / 1e3,
                 std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count(), in_the_middle, mixed, lost);
    CHECK(mixed == 0 && lost == 0);
    CHECK(in_the_middle > times / 20);
}
