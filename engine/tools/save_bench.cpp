// What saving costs the frames: engine_save_bench FOLDER. The folder is made for it and removed at the end.
// Sixty times a second 20 cells are changed and update() is called, as in the game, while an errand saves every three seconds. Only
// the time on the frame's own thread counts. The world has more and more old changes, since those have to be saved again too.
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <print>
#include <thread>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/change/world_save.hpp"

using namespace engine;

namespace {

constexpr int kEdge = 512, kFrames = 1200;

void run(const std::filesystem::path& folder, int old_sections) {
    std::filesystem::remove_all(folder);
    WorldSave save(folder, kEdge);
    Names names;
    names.number("air");
    const CellId glass = names.number("glass"), lamp = names.number("lamp");
    std::size_t old_changes = 0;
    for (int i = 0; i < old_sections; ++i) {  // each section a third full of changes without any order
        std::vector<Change> done;
        const Int3 corner{i % 16 * 32, i / 256 * 32, i / 16 % 16 * 32};
        for (int cell = i % 3; cell < 32 * 32 * 32; cell += 3) {
            done.push_back({corner + Int3{cell & 31, cell >> 10, cell >> 5 & 31}, cell * 7 % 5 < 2 ? glass : lamp});
        }
        save.note(done, names);
        old_changes += done.size();
    }
    const Stopwatch first;
    if (const std::string wrong = save.save(); !wrong.empty()) {
        throw std::runtime_error(wrong);
    }
    const double whole = first.milliseconds();
    std::vector<double> frames;
    Errands errands(3);
    for (int i = 0; i < kFrames; ++i) {
        std::vector<Change> done;
        done.reserve(20);
        for (int x = 0; x < 20; ++x) {
            done.push_back({{(i * 20 + x) % 512, 3 + i % 7, i % 512}, i % 2 == 0 ? glass : lamp});
        }
        const Stopwatch watch;
        save.note(done, names);
        save.update(1.0 / 60, errands);
        frames.push_back(watch.milliseconds());
        std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(std::max(0.0, 1000.0 / 60 - frames.back())));
    }
    for (const std::string& problem : save.take_problems()) {
        std::println("{}", problem);
    }
    std::ranges::sort(frames);
    std::println("{:9} old changes: a frame {:.4f} ms, 99 of 100 under {:.4f}, longest {:.4f}; a save of everything takes {:.0f} ms", old_changes, frames[kFrames / 2], frames[kFrames * 99 / 100], frames.back(), whole);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2 || std::filesystem::exists(argv[1])) {
        std::println(stderr, "engine_save_bench FOLDER, which must not exist yet");
        return 2;
    }
    try {
        for (const int old_sections : {0, 16, 256, 1024}) {
            run(argv[1], old_sections);
        }
        std::filesystem::remove_all(argv[1]);
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        return 1;
    }
}
