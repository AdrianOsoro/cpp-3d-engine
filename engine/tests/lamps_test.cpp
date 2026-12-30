// Which lamps reach which part of the view: no lamp may be missing where its light falls, and few may stand in a list for nothing.
#include <cmath>
#include <print>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/lamps.hpp"

using namespace engine;

namespace {

void test_nobody_is_missing() {
    Dice dice;
    const auto number = [&](double most) { return (static_cast<double>(dice.next(20001)) / 10000 - 1) * most; };
    std::size_t asked = 0, reached = 0, all = 0;
    LampGrid grid;
    for (int view = 0; view < 60; ++view) {
        const Place eye{number(300'000), number(100), number(300'000)};
        const Camera camera = Camera::looking(eye, {eye.x + number(50), eye.y + number(30), eye.z + number(50)}, 40 + static_cast<float>(view), 320, 180);
        std::vector<Lamp> lamps;
        for (int i = 0; i < 200; ++i) {
            const double far = i % 4 == 0 ? 500 : i % 4 == 1 ? 60 : 12;
            lamps.push_back({{eye.x + number(far), eye.y + number(far), eye.z + number(far)}, {1, 1, 1}, 0.2F + static_cast<float>(std::abs(number(i % 7 == 0 ? 60 : 9)))});
        }
        grid.fill(camera, lamps);
        for (int k = 0; k < 2000; ++k) {
            // Half of the points anywhere in view, half close to a lamp, where it counts.
            const double depth = std::exp(std::abs(number(6.5))) * 0.06;
            Vec3 at = (camera.forward + camera.right * static_cast<float>(number(1) * static_cast<double>(camera.half_width)) + camera.up * static_cast<float>(number(1) * static_cast<double>(camera.half_height))) * static_cast<float>(depth);
            if (k % 2 == 0) {
                const Lamp& lamp = lamps[static_cast<std::size_t>(k / 2) % lamps.size()];
                at = lamp.at - camera.eye + Vec3{static_cast<float>(number(1)), static_cast<float>(number(1)), static_cast<float>(number(1))} * (lamp.reach * 0.577F);
                const float ahead = dot(at, camera.forward);
                if (ahead < camera.nearest || std::abs(dot(at, camera.right)) > ahead * camera.half_width || std::abs(dot(at, camera.up)) > ahead * camera.half_height) {
                    continue;
                }
            }
            const LampGrid::List& box = grid.boxes()[static_cast<std::size_t>(LampGrid::box_of(camera, at))];
            const auto listed = grid.lists().subspan(box.from, box.count);
            asked += box.count;
            all += lamps.size();
            for (std::uint32_t i = 0; i < lamps.size(); ++i) {
                const Vec3 way = lamps[i].at - camera.eye - at;
                if (dot(way, way) < lamps[i].reach * lamps[i].reach) {
                    ++reached;
                    CHECK(std::ranges::find(listed, i) != listed.end());
                }
            }
        }
    }
    std::println("{} times a lamp reached a point; {} were asked instead of {}", reached, asked, all);
    CHECK(reached > 10'000 && asked < all / 8);
}

void test_light() {
    CHECK(std::abs(lamp_left(1, 100) - 1) < 1e-4F && std::abs(lamp_left(2, 100) - 0.25F) < 1e-4F && lamp_left(8, 8) == 0 && lamp_left(7.9F, 8) < 1e-4F);
    CHECK(lamp_left(0, 8) == lamp_left(0.05F, 8));
    // A white, dull face straight before it sends back about what `light` says; one that is turned away sends nothing.
    const Material white{.red = 1, .green = 1, .blue = 1, .rough = 1};
    const Lamp lamp{{0, 1, 0}, {2, 1, 0.5F}, 50};
    const Vec3 seen = lit_by(lamp, Vec3{0, -4, 0} + Vec3{0, 1, 0}, white, {0, 1, 0}, {0, -4, 0});
    std::println("a white face one metre before a lamp of 2, 1, 0.5: {:.3f}, {:.3f}, {:.3f}", seen.x, seen.y, seen.z);
    CHECK(std::abs(seen.x - 2) < 0.25F && std::abs(seen.y * 2 - seen.x) < 1e-4F);
    CHECK((lit_by(lamp, {0, -3, 0}, white, {0, -1, 0}, {0, -4, 0}) == Vec3{}));
}

void test_time() {
    Dice dice;
    std::vector<Lamp> lamps;
    for (int i = 0; i < 1000; ++i) {
        lamps.push_back({{dice.next(1000) * 0.1 - 50, dice.next(60) * 0.1, dice.next(1000) * -0.1}, {1, 1, 1}, 4});
    }
    const Camera camera = Camera::looking({0, 6, 4}, {0, 0, -40}, 70, 1920, 1080);
    LampGrid grid;
    grid.fill(camera, lamps);
    const Stopwatch watch;
    for (int i = 0; i < 100; ++i) {
        grid.fill(camera, lamps);
    }
    std::println("1000 lamps: {:.3f} ms for their {} entries", watch.seconds() * 10, grid.lists().size());
    CHECK(grid.lists().size() > 1000);
}

}  // namespace

int main() {
    test_light();
    test_nobody_is_missing();
    test_time();
}
