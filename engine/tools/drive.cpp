// A drive in real time through saved regions, with what each frame costs:
// The four regions round the middle of the city are repeated without end, so every metre is as dense as the city centre.
//   engine_drive FOLDER FROM_X,Z TO_X,Z METRES_A_SECOND,VIEW,MEGABYTES,THREADS [PICTURES_FOLDER]
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <print>
#include <thread>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/view/world_loader.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

class EndlessCity : public replica::RegionFolder {
public:
    using RegionFolder::RegionFolder;
    std::optional<Region> load(int x, int z) override {
        const Int3 from{-(x & 1), 0, -(z & 1)};
        std::optional<Region> region = RegionFolder::load(from.x, from.z);
        if (region) {
            const Int3 shift = (Int3{x, 0, z} - from) * kRegionEdge;
            region->low = region->low + shift;
            region->high = region->high + shift;
            region->notes.clear();
        }
        return region;
    }
};

double most_memory_of_program() {
    std::ifstream file("/proc/self/status");
    for (std::string line; std::getline(file, line);) {
        if (line.starts_with("VmHWM:")) {
            return std::stod(line.substr(6)) / 1024;
        }
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::println(stderr, "engine_drive FOLDER FROM_X,Z TO_X,Z METRES_A_SECOND,VIEW,MEGABYTES,THREADS [PICTURES]");
        return 2;
    }
    const auto from = tools::numbers(argv[2]), to = tools::numbers(argv[3]), how = tools::numbers(argv[4]);
    const double speed = how.at(0), way = std::hypot(to.at(0) - from.at(0), to.at(1) - from.at(1));
    LoadRules rules;
    rules.view = how.at(1);
    rules.memory = static_cast<std::size_t>(how.at(2) * 1e6);
    constexpr double kEyeHeight = 60;
    EndlessCity world(argv[1], std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    Jobs jobs;
    constexpr int kWidth = 1000, kHeight = 560;
    SoftwarePainter painter(kWidth, kHeight, jobs);
    Errands errands(static_cast<unsigned>(how.at(3)));
    WorldLoader loader(world, painter, errands, rules);
    const engine::Vec3 velocity{static_cast<float>((to[0] - from[0]) / way * speed), 0, static_cast<float>((to[1] - from[1]) / way * speed)};
    const auto eye_at = [&](double metres) { return Place{from[0] + (to[0] - from[0]) * metres / way, kEyeHeight, from[1] + (to[1] - from[1]) * metres / way}; };
    const auto camera_at = [&](double metres) {
        const Place eye = eye_at(metres);
        return Camera::looking(eye, {eye.x + static_cast<double>(velocity.x), eye.y - speed * 0.15, eye.z + static_cast<double>(velocity.z)}, 75, kWidth, kHeight);
    };
    std::vector<DrawItem> items;
    Stopwatch watch;
    do {
        loader.update(eye_at(0), {});
        loader.choose(camera_at(0), items);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    } while (loader.state().under_way > 0 || loader.state().late > 0 || loader.state().gaps > 0);
    std::println("start: {:.1f} s until all is there, {} columns, {:.0f} MB", watch.seconds(), loader.state().columns, static_cast<double>(loader.state().memory) / 1e6);

    constexpr double kFrame = 1.0 / 60;
    std::vector<double> costs, choosing;
    std::size_t gaps = 0, late_frames = 0, frames = 0, most_items = 0;
    double least_detail = 1;
    int picture = 0;
    double paused = 0;  // while a picture is drawn, which a graphics card would do beside
    watch.restart();
    for (double now = 0; now * speed < way; now = watch.seconds() - paused) {
        const Stopwatch frame;
        loader.update(eye_at(now * speed), velocity);
        costs.push_back(frame.milliseconds());
        loader.choose(camera_at(now * speed), items);
        choosing.push_back(frame.milliseconds() - costs.back());
        ++frames;
        gaps += loader.state().gaps;
        late_frames += loader.state().late > 0 ? 1 : 0;
        most_items = std::max(most_items, items.size());
        least_detail = std::min(least_detail, loader.state().detail);
        if (argc > 5 && now * speed >= way * (picture + 0.5) / 3) {
            const Stopwatch drawing;
            painter.draw(camera_at(now * speed), items);
            std::filesystem::create_directories(argv[5]);
            write_png(std::filesystem::path(argv[5]) / std::format("drive{}.png", picture++), kWidth, kHeight, painter.rgb());
            paused += drawing.seconds();
        }
        std::this_thread::sleep_for(std::chrono::duration<double>(kFrame - frame.seconds()));
    }
    const auto say = [](std::string_view what, std::vector<double>& list) {
        std::ranges::sort(list);
        const auto part = [&](double p) { return list[static_cast<std::size_t>(static_cast<double>(list.size() - 1) * p)]; };
        std::println("{} in a frame: half under {:.2f} ms, 99 % under {:.2f} ms, 99.9 % under {:.2f} ms, longest {:.2f} ms", what, part(0.5), part(0.99), part(0.999), list.back());
    };
    std::println("{:.0f} m at {:.0f} m/s: {} frames, {} gaps, {} frames with something late, up to {} meshes in view", way, speed, frames, gaps, late_frames, most_items);
    say("update", costs);
    say("choose", choosing);
    std::println("memory: at most {:.0f} of {:.0f} MB kept, detail never under {:.2f}; the whole program {:.0f} MB", static_cast<double>(loader.state().most_memory) / 1e6, how[2], least_detail, most_memory_of_program());
    for (const std::string& problem : loader.state().problems) {
        std::println("problem: {}", problem);
    }
}
