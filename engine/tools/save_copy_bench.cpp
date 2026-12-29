// How long the frame's thread is held up by saving:
//   engine_save_copy_bench FOLDER
// The save itself runs in an errand. What the frame does is to copy what is unsaved, and to note changes while the errand works
// on that copy. FOLDER decides which disk is measured; a folder of its own is made in it and removed again.
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <print>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#include "engine/change/world_save.hpp"

using namespace engine;

namespace {

using Clock = std::chrono::steady_clock;

// By the clock, and what this thread worked in that time. On a busy computer the first is longer whenever others get their turn.
struct Took {
    double clock = 0, work = 0;
};
double worked() {
    timespec now{};
    ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return static_cast<double>(now.tv_sec) * 1e3 + static_cast<double>(now.tv_nsec) / 1e6;
}
template <typename Action>
Took milliseconds(Action action) {
    const auto begin = Clock::now();
    const double before = worked();
    action();
    const double work = worked() - before;
    return {std::chrono::duration<double, std::milli>(Clock::now() - begin).count(), work};
}

double middle(std::vector<double> all) {
    std::ranges::nth_element(all, all.begin() + static_cast<std::ptrdiff_t>(all.size() / 2));
    return all[all.size() / 2];
}

// `built` sections hold changes from before; `changed` of them are changed anew before each save.
void measure(const std::filesystem::path& folder, int built, int changed) {
    constexpr int kEdge = 512, kAcross = kEdge / 32, kRounds = 40, kEach = 20;
    std::filesystem::remove_all(folder);
    {
        Names names;
        names.number("air");
        const CellId kinds[]{names.number("glass"), names.number("stone")};
        WorldSave save(folder, kEdge);
        const auto change = [&](int sections, CellId id, int cell) {
            std::vector<Change> out;
            for (int i = 0; i < sections; ++i) {
                for (int k = 0; k < kEach; ++k) {
                    out.push_back({{i % kAcross * 32 + k, i / (kAcross * kAcross) * 32 + cell % 32, i / kAcross % kAcross * 32}, id});
                }
            }
            return out;
        };
        save.note(change(built, kinds[0], 0), names);
        if (const std::string wrong = save.save(); !wrong.empty()) {
            throw std::runtime_error(wrong);
        }
        Errands errands(1);
        std::vector<double> copies, copy_work, notes, whole;
        double note_work = 0;
        for (int round = 1; round <= kRounds; ++round) {
            const std::vector<Change> one = change(1, kinds[round % 2], round + 7);
            save.save();  // what was noted in the last round
            save.note(change(changed, kinds[round % 2], round), names);
            const auto begin = Clock::now();
            const Took copy = milliseconds([&] { save.update(1000, errands); });
            copies.push_back(copy.clock);
            copy_work.push_back(copy.work);
            double longest = 0;
            while (!save.is_idle()) {
                const Took note = milliseconds([&] { save.note(one, names); });
                longest = std::max(longest, note.clock);
                note_work = std::max(note_work, note.work);
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
            whole.push_back(std::chrono::duration<double, std::milli>(Clock::now() - begin).count());
            notes.push_back(longest);
            if (const auto problems = save.take_problems(); !problems.empty()) {
                throw std::runtime_error(problems.front());
            }
        }
        std::println("{:5} of {:5} sections changed: copy {:.3f} ms, at most {:.3f} (work: at most {:.3f}); longest note() meanwhile usually {:.3f} ms, at most {:.3f} (work: at most {:.3f}); the errand {:.1f} ms",
                     changed, built, middle(copies), std::ranges::max(copies), std::ranges::max(copy_work), middle(notes), std::ranges::max(notes), note_work, middle(whole));
    }
    std::filesystem::remove_all(folder);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::println(stderr, "engine_save_copy_bench FOLDER");
        return 2;
    }
    const std::filesystem::path folder = std::filesystem::path(argv[1]) / "save_copy_bench";
    for (const auto& [built, changed] : {std::pair{1, 1}, {100, 1}, {100, 100}, {2000, 1}, {2000, 100}, {2000, 2000}}) {
        measure(folder, built, changed);
    }
}
