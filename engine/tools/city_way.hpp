// What the programs share that measure the graphics card in the city: the walk from the station to the university, always the
// same, a city without an end, and how loaded the computer is.
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <print>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "engine/base/errands.hpp"
#include "engine/physics/walker.hpp"
#include "engine/view/loaded_land.hpp"
#include "engine/view/world_loader.hpp"

namespace tools {

inline constexpr int kWidth = 1920, kHeight = 1080;
inline constexpr double kStep = 1.0 / 60;

class Repeated : public engine::WorldSource {
public:
    explicit Repeated(engine::WorldSource& source) : source_(source) {}
    std::optional<engine::Region> load(int x, int z) override {
        const int from_x = around(x, -3, 6), from_z = around(z, -4, 6);  // the regions -3..2 and -4..1 are there
        std::optional<engine::Region> region = source_.load(from_x, from_z);
        if (region) {
            for (engine::Int3* corner : {&region->low, &region->high}) {
                corner->x += (x - from_x) * engine::kRegionEdge;
                corner->z += (z - from_z) * engine::kRegionEdge;
            }
        }
        return region;
    }
    std::string name_of_empty() override { return source_.name_of_empty(); }
    std::vector<engine::Look> looks_of(std::span<const std::string> names) override { return source_.looks_of(names); }
    std::vector<engine::Material> materials() override { return source_.materials(); }
    std::vector<engine::Feel> feels_of(std::span<const std::string> names) override { return source_.feels_of(names); }

private:
    static int around(int at, int first, int count) { return ((at - first) % count + count) % count + first; }
    engine::WorldSource& source_;
};

class Nobody : public engine::Painter {  // for finding the way
public:
    void use_materials(std::span<const engine::Material>) override {}
    engine::MeshHandle keep(const engine::Mesh&) override { return engine::MeshHandle{}; }
    void forget(engine::MeshHandle) override {}
    void draw(const engine::Camera&, std::span<const engine::DrawItem>) override {}
};

inline double number_in(const std::filesystem::path& file) {
    std::ifstream in(file);
    double value = 0;
    in >> value;
    return value;
}

// The card's own clock and what card and processor take from the battery, where the system tells it (AMD on Linux).
struct Sensors {
    std::filesystem::path folder;
    Sensors() {
        std::error_code none;
        for (const auto& entry : std::filesystem::directory_iterator("/sys/class/hwmon", none)) {
            std::string name;
            std::ifstream(entry.path() / "name") >> name;
            if (name == "amdgpu") {
                folder = entry.path();
            }
        }
    }
    double megahertz() const { return number_in(folder / "freq1_input") / 1e6; }
    double watts() const { return number_in(folder / "power1_input") / 1e6; }
    double busy() const { return number_in(folder / "device/gpu_busy_percent"); }
};

inline void say_load(const Sensors& sensors, std::string_view when) {
    std::println("load {}: {:.1f} programs of the last minute on {} threads; card {:.0f} % busy at {:.0f} MHz, {:.0f} W", when, number_in("/proc/loadavg"), std::thread::hardware_concurrency(), sensors.busy(), sensors.megahertz(), sensors.watts());
}

struct Gaze {
    engine::Place at;
    engine::Vec3 forward;
};

inline engine::Camera camera_at(const Gaze& gaze) {
    const engine::Place ahead{gaze.at.x + gaze.forward.x, gaze.at.y + gaze.forward.y, gaze.at.z + gaze.forward.z};
    return engine::Camera::looking(gaze.at, ahead, 80, kWidth, kHeight);
}

// Along the walk engine/tools/walks/rmit.txt. A view of 300 m is enough to walk on.
inline std::vector<Gaze> find_way(engine::WorldSource& world) {
    const std::vector<std::pair<double, double>> corners{{-48, -168}, {-190, -431}, {-350, -728}, {-437, -896}, {-490, -1003}};
    Nobody nobody;
    engine::Errands errands(4);
    engine::LoadRules rules;
    rules.view = 300;
    engine::WorldLoader loader(world, nobody, errands, rules);
    engine::LoadedLand land;
    engine::Player player({24, 40, -36});
    std::vector<Gaze> way;
    std::vector<engine::DrawItem> items;
    std::size_t next = 0;
    double closest = 1e9, waited = -3;
    for (int frame = 0; next < corners.size() && waited < 20; ++frame) {
        const engine::Eye eye = player.eye();
        do {  // the way must not depend on how quick the disk is
            loader.update(eye.at, {});
            loader.choose(camera_at({eye.at, eye.forward()}), items);
            if (loader.state().under_way > 0) {
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
        } while (loader.state().under_way > 0 || loader.near_regions().empty());
        land.update(loader);
        const double x = corners[next].first - eye.at.x, z = corners[next].second - eye.at.z, distance = std::hypot(x, z);
        if (distance < 1.5) {
            ++next;
            closest = 1e9;
            continue;
        }
        waited += kStep;
        if (distance < closest - 0.5) {
            closest = distance;
            waited = std::min(waited, 0.0);
        }
        engine::Wishes wishes;
        const double turn = std::remainder(std::atan2(x, -z) - static_cast<double>(eye.yaw), 2 * std::numbers::pi);
        wishes.turn_right = static_cast<float>(std::clamp(turn, -4 * kStep, 4 * kStep));
        wishes.forward = std::abs(turn) < 0.5 ? 1 : 0;
        wishes.run = true;
        if (waited > 0.5) {
            wishes.right = waited < 1.5 ? 1.0F : waited < 4 ? -1.0F : 1.0F;
            wishes.jump = true;
        }
        player.frame(land.cells(), land.solids(), kStep, wishes);
        if (frame > 120) {  // it has landed
            way.push_back({player.eye().at, player.eye().forward()});
        }
    }
    std::println("the way: {} steps, {} of {} corners reached, ends at {:.0f} {:.0f} {:.0f}", way.size(), next, corners.size(), way.back().at.x, way.back().at.y, way.back().at.z);
    return way;
}

}  // namespace tools
