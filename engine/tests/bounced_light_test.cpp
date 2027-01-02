// Light from wall to wall against what can be worked out by hand, and the tree of triangles against looking at every single one.
#include "engine/view/bounced_light.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

float some(std::uint32_t& seed) {  // from -1 to 1
    seed = seed * 1664525 + 1013904223;
    return static_cast<float>(seed >> 8) * 0x1p-23F - 1;
}
Vec3 some_place(std::uint32_t& seed) { const float x = some(seed), y = some(seed); return {x, y, some(seed)}; }
bool near(float a, float b, float by) { return std::abs(a - b) <= by; }

void test_tree() {
    std::uint32_t seed = 5;
    std::vector<Vec3> corners;
    for (int i = 0; i < 700; ++i) {
        const Vec3 at = some_place(seed) * 10;
        corners.insert(corners.end(), {at, at + some_place(seed) * 2.5F, at + some_place(seed) * 2.5F});
    }
    for (int i = 0; i < 40; ++i) {  // and some that all lie in one place
        corners.insert(corners.end(), {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}});
    }
    const TriangleTree tree(corners);
    int met = 0;
    for (int i = 0; i < 3000; ++i) {
        const Vec3 from = some_place(seed) * 14;
        Vec3 way = unit(some_place(seed));
        if (i % 10 == 0) {
            way = {0, i % 20 == 0 ? 1.0F : -1.0F, 0};
        }
        const float most = i % 3 == 0 ? 5.0F : 100.0F;
        float nearest = most;
        for (std::size_t j = 0; j < corners.size(); j += 3) {
            const Vec3 a = corners[j], b = corners[j + 1] - a, c = corners[j + 2] - a, normal = cross(b, c);
            const float far = dot(a - from, normal) / dot(way, normal);
            if (!(far > 0 && far < nearest)) {
                continue;
            }
            const Vec3 at = from + way * far - a;  // within all three sides?
            const float u = dot(cross(at, c), normal), v = dot(cross(b, at), normal), all = dot(normal, normal);
            nearest = u >= 0 && v >= 0 && u + v <= all ? far : nearest;
        }
        const TriangleTree::Hit hit = tree.first(from, way, most);
        CHECK(near(hit.far, nearest, 0.001F));
        CHECK((hit.which == TriangleTree::kNone) == (nearest == most) && tree.any(from, way, most) == (nearest < most));
        met += nearest < most ? 1 : 0;
    }
    std::println("{} of 3000 rays meet something", met);
    CHECK(met > 600 && met < 2700);
    CHECK(TriangleTree().first({}, {0, 1, 0}, 9).which == TriangleTree::kNone);
    CHECK(throws<std::invalid_argument>([] { const std::vector<Vec3> two(2); const TriangleTree wrong(two); }));
    CHECK(throws<std::invalid_argument>([] { const std::vector<Vec3> nowhere{{}, {1, 0, 0}, {0, NAN, 0}}; const TriangleTree wrong(nowhere); }));
}

Shape box(Vec3 low, Vec3 high, bool from_within = false) {
    Shape shape;
    for (int side = 0; side < 6; ++side) {
        const float way = side % 2 == 0 ? 1.0F : -1.0F;
        const Vec3 normal = side < 2 ? Vec3{way, 0, 0} : side < 4 ? Vec3{0, way, 0} : Vec3{0, 0, way}, right = side < 2 ? Vec3{0, 1, 0} : side < 4 ? Vec3{0, 0, 1} : Vec3{1, 0, 0}, up = cross(normal, right);
        const Vec3 middle = (low + high) * 0.5F, half = (high - low) * 0.5F;
        const auto first = static_cast<std::uint32_t>(shape.corners.size());
        for (const auto& [u, v] : {std::pair{-1.0F, -1.0F}, {1.0F, -1.0F}, {1.0F, 1.0F}, {-1.0F, 1.0F}}) {
            const Vec3 at = normal + right * u + up * v;
            shape.corners.push_back({.at = middle + Vec3{at.x * half.x, at.y * half.y, at.z * half.z}, .normal = normal});
        }
        for (const std::uint32_t corner : from_within ? std::array{0U, 2U, 1U, 0U, 3U, 2U} : std::array{0U, 1U, 2U, 0U, 2U, 3U}) {
            shape.triangles.push_back(first + corner);
        }
    }
    return shape;
}

Daylight dark() {
    Daylight day = afternoon();
    day.sun_light = {}, day.sky_light = {}, day.clear_sky_light = {}, day.clouds_see = {};
    std::ranges::fill(day.sky, std::array<float, 4>{});
    std::ranges::fill(day.soft, Vec3{});
    day.glowing = 1;
    return day;
}

// In a closed room whose walls all shine with 1 and throw back a half, there is 1 + 1/2 + 1/4 + ... = 2 everywhere.
void test_room(Jobs& jobs) {
    BouncedLight light({.low = {0.5, 0.5, 0.5}, .counts = {5, 5, 5}, .apart = 1});
    light.add(box({0, 0, 0}, {5, 5, 5}, true), {}, {0.5F, 0.5F, 0.5F}, {1, 1, 1});
    const Daylight day = dark();
    const LightProbes probes = light.under(day, jobs);
    for (const Probe& probe : probes.probes) {
        CHECK(probe.counts == 1);
        CHECK(std::ranges::all_of(probe.light, [](Vec3 side) { return near(side.x, 2, 0.01F) && near(side.z, 2, 0.01F); }));
    }
    CHECK(near(light_on(probes, day, {2.2, 0, 3.1}, {0, 1, 0}).y, 2, 0.01F));
}

// White walls send light on for a long time: with 0.98 there is fifty times as much in the end as they shine with. And nothing throws back more than it gets,
// whatever colour it is said to have, or the light would grow without end.
void test_white_room(Jobs& jobs) {
    const auto in_room = [&](float back) {
        BouncedLight light({.low = {0.5, 0.5, 0.5}, .counts = {5, 5, 5}, .apart = 1});
        light.add(box({0, 0, 0}, {5, 5, 5}, true), {}, {back, back, back}, {1, 1, 1});
        const Daylight day = dark();
        return light_on(light.under(day, jobs), day, {2.2, 0, 3.1}, {0, 1, 0}).y;
    };
    const float white = in_room(0.98F), whiter = in_room(3);
    std::println("in a room that throws back 0.98 there is {:.2f} times what its walls shine with, of 50; and {:.2f} if it is said to throw back three times what it gets", white, whiter);
    CHECK(near(white, 50, 0.5F));
    CHECK(whiter == white);
}

// A closed white room with a small lamp in it, beside ground in full sun: what the lamp gives is the same by day and by night.
void test_room_beside_sun(Jobs& jobs) {
    BouncedLight light({.low = {-6.5, 0.5, -6.5}, .counts = {8, 3, 8}, .apart = 2});
    light.add(box({-60, -1, -60}, {60, 0, 60}), {}, {0.5F, 0.5F, 0.5F});
    constexpr float kThick = 0.1F, kWide = 5, kHigh = 3;
    const Vec3 white{0.9F, 0.9F, 0.9F};
    for (const auto& [low, high] : {std::pair{Vec3{-kThick, 0.01F, -kThick}, Vec3{kWide + kThick, kThick, kWide + kThick}}, {Vec3{-kThick, kHigh, -kThick}, Vec3{kWide + kThick, kHigh + kThick, kWide + kThick}},
                                    {Vec3{-kThick, 0, -kThick}, Vec3{0, kHigh, kWide + kThick}}, {Vec3{kWide, 0, -kThick}, Vec3{kWide + kThick, kHigh, kWide + kThick}},
                                    {Vec3{0, 0, -kThick}, Vec3{kWide, kHigh, 0}}, {Vec3{0, 0, kWide}, Vec3{kWide, kHigh, kWide + kThick}}}) {
        light.add(box(low, high), {}, white);
    }
    const Lamp lamp{.at = {2.1, 2.2, 2.7}, .light = {0.02F, 0.02F, 0.02F}, .reach = 20};
    light.use_lamps({&lamp, 1});
    const auto inside = [&](const Daylight& day) { return static_cast<double>(light_on(light.under(day, jobs), day, {3.3, kThick, 1.9}, {0, 1, 0}).y); };
    const double by_night = inside(dark()), by_day = inside(afternoon());
    std::println("in a closed room with a lamp there is {:.5f} by night and {:.5f} by day, {:+.2f} %", by_night, by_day, 100 * (by_day / by_night - 1));
    CHECK(by_night > 0 && std::abs(by_day / by_night - 1) < 0.005);
}

// A lamp in a white room as round as a ball, wherever it hangs there: on each wall lies what comes from the lamp itself and what the walls throw on, and of that
// every one sends the same to every other. With I from the lamp at one metre, a radius r and walls that throw back a, all that the walls send to a face is
// a I / r^2 / (1 - a); from a lamp in the middle there is I / r^2 / (1 - a) in all.
void test_lamp(Jobs& jobs) {
    constexpr float kRadius = 3, kBack = 0.6F;
    Shape room = ball(64);
    for (std::size_t i = 0; i < room.triangles.size(); i += 3) {
        std::swap(room.triangles[i + 1], room.triangles[i + 2]);  // seen from within
    }
    for (ShapeCorner& corner : room.corners) {
        corner.at = corner.at * kRadius;
    }
    BouncedLight light({.low = {-3, -3, -3}, .counts = {7, 7, 7}, .apart = 1});
    light.add(room, {}, {kBack, kBack, kBack});
    const Daylight day = dark();
    for (const Place at : {Place{0, 0, 0}, Place{1.1, -0.7, 0.9}}) {
        const Lamp lamp{.at = at, .light = {5, 2, 1}, .reach = 200};
        light.use_lamps({&lamp, 1});
        const LightProbes probes = light.under(day, jobs);
        double worst = 0;
        for (const Vec3 way : {Vec3{0, 1, 0}, unit({1, 2, 3}), unit({-3, 1, 0.5F}), unit({0.2F, -1, -1})}) {
            const float walls = light_on(probes, day, Place{} + way * kRadius, way * -1).x, should = kBack * 5 / (kRadius * kRadius) / (1 - kBack);
            worst = std::max(worst, std::abs(static_cast<double>(walls / should) - 1));
            if (at == Place{}) {
                const float all = walls + lamp.light.x * lamp_left(kRadius, lamp.reach), in_all = 5 / (kRadius * kRadius) / (1 - kBack);
                CHECK(near(all, in_all, 0.03F * in_all));
            }
        }
        std::println("a lamp at {} {} {} in a round room: what the walls send is at most {:.2f} % off", at.x, at.y, at.z, worst * 100);
        CHECK(worst < 0.03);
    }
    light.use_lamps({});  // and without it there is nothing, not a little
    const LightProbes none = light.under(day, jobs);
    CHECK(std::ranges::all_of(none.probes, [](const Probe& probe) { return std::ranges::all_of(probe.light, [](Vec3 side) { return side == Vec3{}; }); }));
}

// What stands before a lamp keeps its light from what lies behind, but for the lamp's own body.
void test_lamp_behind_wall(Jobs& jobs) {
    const auto at_ground = [&](bool wall, float body) {
        BouncedLight light({.low = {-3, 0.5, -3}, .counts = {4, 2, 4}, .apart = 2});
        light.add(box({-20, -1, -20}, {20, 0, 20}), {}, {0.5F, 0.5F, 0.5F});
        light.add(box({-0.2F, 2.3F, -0.2F}, {0.2F, 2.7F, 0.2F}), {}, {0.5F, 0.5F, 0.5F});  // the lamp's glass
        if (wall) {
            light.add(box({-20, 1.9F, -20}, {20, 2, 20}), {}, {});
        }
        const Lamp lamp{.at = {0, 2.5, 0}, .light = {1, 1, 1}, .reach = 20, .body = body};
        light.use_lamps({&lamp, 1});
        const Daylight day = dark();
        return light_on(light.under(day, jobs), day, {1, 1, 1}, {0, -1, 0}).x;
    };
    std::println("a lamp over the ground gives {:.4f} from below; its glass takes {:.4f} of it if it counts, and behind a wall it is {:.4f}", at_ground(false, 0.4F), at_ground(false, 0), at_ground(true, 0.4F));
    CHECK(at_ground(false, 0.4F) > 0.02F && at_ground(false, 0) == 0 && at_ground(true, 0.4F) == 0);
}

// With nothing round it, a probe gets what Daylight says that the sky gives.
void test_open(Jobs& jobs) {
    BouncedLight light({.low = {0, 2, 0}, .counts = {2, 2, 2}, .apart = 2});
    const Daylight& day = afternoon();
    const LightProbes probes = light.under(day, jobs);
    for (std::size_t side = 0; side < 6; ++side) {
        const Vec3 is = probes.probes[3].light[side], should = day.sky_light[side];
        std::println("side {}: {:.3f} {:.3f} {:.3f}, the sky says {:.3f} {:.3f} {:.3f}", side, is.x, is.y, is.z, should.x, should.y, should.z);
        CHECK(near(is.x, should.x, 0.03F * should.x) && near(is.y, should.y, 0.03F * should.y) && near(is.z, should.z, 0.03F * should.z));
    }
}

// A red wall in the sun tints white ground before it, the more the nearer, and black ground lies as dark under a roof as it should.
void test_street(Jobs& jobs) {
    BouncedLight light({.low = {-9, 0.5, -3}, .counts = {10, 4, 10}, .apart = 2});
    light.add(box({-40, -1, -40}, {40, 0, 40}), {}, {0.4F, 0.4F, 0.4F});
    const Vec3 to_sun = kAfternoonSun;
    light.add(box({-10, 0, 1}, {10, 6, 3}), {}, {0.6F, 0.05F, 0.05F});  // its north side is in the sun
    CHECK(to_sun.z < 0);
    const Daylight& day = afternoon();
    const auto began = std::chrono::steady_clock::now();
    const LightProbes probes = light.under(day, jobs);
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    const auto red = [&](Place at, Vec3 normal) { const Vec3 is = light_on(probes, day, at, normal); return is.x / is.z; };
    const float at_wall = red({0, 0, 0}, {0, 1, 0}), away = red({0, 0, -3}, {0, 1, 0}), open = day.sky_light[2].x / day.sky_light[2].z;
    std::println("red over blue: {:.2f} at the wall, {:.2f} three metres away, {:.2f} under the sky; {:.1f} ms", at_wall, away, open, took);
    CHECK(at_wall > away * 1.1F && away > open);
    // Towards the ground in the sun it is brighter than Daylight's own guess, and within the wall no probe counts.
    CHECK(std::ranges::count_if(probes.probes, [](const Probe& one) { return one.counts == 0; }) > 5);
    const Vec3 beyond = light_on(probes, day, {300, 0, 0}, {0, 1, 0});
    CHECK(beyond == sky_light_on(day, {0, 1, 0}));
    const std::vector<Probe> first(probes.wide_probes.begin(), probes.wide_probes.end());
    const LightProbes again = light.under(day, jobs);
    Jobs alone(1);
    BouncedLight same({.low = {-9, 0.5, -3}, .counts = {10, 4, 10}, .apart = 2});
    same.add(box({-40, -1, -40}, {40, 0, 40}), {}, {0.4F, 0.4F, 0.4F});
    same.add(box({-10, 0, 1}, {10, 6, 3}), {}, {0.6F, 0.05F, 0.05F});
    const LightProbes by_one = same.under(day, alone);
    const auto same_light = [](const Probe& a, const Probe& b) { return a.light == b.light && a.counts == b.counts; };
    CHECK(std::ranges::equal(again.probes, by_one.probes, same_light) && std::ranges::equal(again.wide_probes, by_one.wide_probes, same_light) && std::ranges::equal(first, again.wide_probes, same_light));
}

// One walks along a street that goes on beyond the grid of probes, and out of it: the light follows what stands there, and no line on the ground shows where a grid
// ends. What it should be is known from a grid that is long enough for all of it.
void test_edge(Jobs& jobs, int high) {
    const auto build = [](BouncedLight& light) {
        light.add(box({-400, -1, -400}, {400, 0, 400}), {}, {0.3F, 0.3F, 0.3F});
        for (int i = -12; i <= 12; ++i) {
            const auto x = static_cast<float>(i) * 12;
            light.add(box({x - 5, 0, 6}, {x + 5, 7, 14}), {}, {0.5F, 0.35F, 0.25F});
            light.add(box({x - 5, 0, -14}, {x + 5, 7, -6}), {}, {0.3F, 0.35F, 0.5F});
        }
    };
    BouncedLight light({.low = {-20, 0.5, -11}, .counts = {21, high, 12}, .apart = 2}), everywhere({.low = {-20, 0.5, -11}, .counts = {81, high, 12}, .apart = 2});
    build(light), build(everywhere);
    const Daylight& day = afternoon();
    const LightProbes is = light.under(day, jobs), should = everywhere.under(day, jobs);
    double worst = 0, off = 0;
    for (const auto& [normal, above] : {std::pair{Vec3{0, 1, 0}, 0.0}, {Vec3{0, -1, 0}, 1.0}, {Vec3{1, 0, 0}, 1.5}, {Vec3{-1, 0, 0}, 1.5}, {Vec3{0, 0, 1}, 1.5}, {Vec3{0, 0, -1}, 1.5}}) {
        const auto seen = [&](const LightProbes& all, double x) { return static_cast<double>(light_on(all, day, {x, above, 0}, normal).y); };
        double worst_here = 0, where = 0;
        for (double x = 0; x < 90; x += 0.5) {
            const auto change = [&](const LightProbes& all) { return std::abs(seen(all, x + 1) / seen(all, x) - 1); };  // from one metre to the next
            if (const double more = change(is) - change(should); more > worst_here) {
                worst_here = more, where = x;
            }
            off = std::max(off, std::abs(seen(is, x) / seen(should, x) - 1));
        }
        std::println("  a face to {} {} {}: at most {:.2f} % a metre, {} m along", normal.x, normal.y, normal.z, worst_here * 100, where);
        worst = std::max(worst, worst_here);
    }
    std::println("over the edge of the probes, {} of them high: the light changes by at most {:.2f} % a metre more than it should, and is never more than {:.1f} % off", high, worst * 100, off * 100);
    CHECK(worst < 0.02);
}

// At the last probes of the fine grid stands a pillar with one of them in it, or a wall goes through: nobody knows what lies behind, but no line on the ground shows it.
void test_edge_with_something(Jobs& jobs, bool pillar) {
    BouncedLight light({.low = {-10, 0.5, -10}, .counts = {11, 3, 11}, .apart = 2});
    light.add(box({-60, -1, -60}, {60, 0, 60}), {}, {0.4F, 0.4F, 0.4F});
    light.add(box({-9, 0, -9}, {4, 5, -3}), {}, {0.6F, 0.2F, 0.1F});
    if (pillar) {
        light.add(box({9.5F, 0, -0.5F}, {10.3F, 4, 0.5F}), {}, {0.5F, 0.5F, 0.5F});
    } else {
        light.add(box({9, 0, -2.9F}, {9.1F, 4, 2.9F}), {}, {0.5F, 0.5F, 0.5F});
    }
    const Daylight& day = afternoon();
    const LightProbes probes = light.under(day, jobs);
    constexpr double kStep = 0.05;
    double outwards = 0, along = 0;
    for (double x = 10.4; x < 24; x += kStep) {
        for (double z = -6; z < 6; z += kStep) {
            const auto at = [&](double a, double b) { return static_cast<double>(light_on(probes, day, {a, 0, b}, {0, 1, 0}).y); };
            const double here = at(x, z);
            outwards = std::max(outwards, std::abs(at(x + kStep, z) / here - 1)), along = std::max(along, std::abs(at(x, z + kStep) / here - 1));
        }
    }
    std::println("beyond {} at the edge the light changes by at most {:.2f} % in five centimetres outwards, {:.2f} % along the edge", pillar ? "a pillar" : "a wall", outwards * 100, along * 100);
    // Right beside the pillar, where the nearest probe lies in it, two cubes each take the mean of their own others, and for a metre and a half one can tell where they meet.
    CHECK(outwards < 0.02 && along < (pillar ? 0.09 : 0.02));
}

// A street with a hundred lamps. One that goes out or changes its colour costs no more than light that goes from wall to wall, one that is carried about only its own rays; and
// all of it is the same as if it were worked out for the first time.
void test_many_lamps(Jobs& jobs) {
    const auto build = [](BouncedLight& light) {
        light.add(box({-60, -1, -60}, {60, 0, 60}), {}, {0.3F, 0.3F, 0.3F});
        for (int i = 0; i < 24; ++i) {
            const float x = static_cast<float>(i % 6) * 7 - 20, z = static_cast<float>(i / 6) * 9 - 15;
            light.add(box({x, 0, z}, {x + 4, 3 + static_cast<float>(i % 3), z + 5}), {}, {0.5F, 0.45F, 0.4F});
        }
    };
    std::vector<Lamp> lamps(100);
    for (std::size_t i = 0; i < lamps.size(); ++i) {
        lamps[i] = {.at = {static_cast<double>(i % 10) * 4 - 19, 2.7, static_cast<double>(i / 10) * 4 - 18}, .light = {1, 0.8F, 0.5F}, .reach = 24};
    }
    const ProbeBox grid{.low = {-20, 0.5, -20}, .counts = {21, 5, 21}, .apart = 2};
    BouncedLight light(grid);
    build(light);
    const Daylight day = daylight_at(unit({-0.9F, 0.2F, 0}));
    const auto took = [&](BouncedLight& of) {
        const auto began = std::chrono::steady_clock::now();
        of.under(day, jobs);
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    };
    const auto as_new = [&] {
        BouncedLight fresh(grid);
        build(fresh), fresh.use_lamps(lamps);
        fresh.under(day, jobs);
        const auto same = [](const Probe& a, const Probe& b) { return a.light == b.light && a.counts == b.counts; };
        return std::ranges::equal(light.last().probes, fresh.last().probes, same) && std::ranges::equal(light.last().wide_probes, fresh.last().wide_probes, same);
    };
    const double without = took(light);
    light.use_lamps(lamps);
    const double first = took(light);
    lamps[40].light = {}, lamps[41].light = {0.1F, 0.2F, 2};
    light.use_lamps(lamps);
    const double coloured = took(light);
    CHECK(as_new());
    lamps[50].at.x += 0.5;
    light.use_lamps(lamps);
    const double moved = took(light);
    CHECK(as_new());
    lamps.erase(lamps.begin() + 7), lamps.push_back(lamps[3]);
    light.use_lamps(lamps);
    const double swapped = took(light);
    CHECK(as_new());
    std::println("{} probes: {:.0f} ms without lamps and for the first time; {:.0f} ms more with a hundred lamps, {:.0f} ms when two change their colour, {:.0f} ms when one moves, {:.0f} ms when one is taken away",
                 light.last().count(), without, first, coloured, moved, swapped);
    CHECK(coloured < first / 3 && moved < first / 3);
}

void test_wrong() {
    CHECK(throws<std::invalid_argument>([] { const BouncedLight wrong({.low = {}, .counts = {1, 2, 2}, .apart = 1}); }));
    CHECK(throws<std::invalid_argument>([] { const BouncedLight wrong({.low = {}, .counts = {2, 2, 2}, .apart = 0}); }));
    CHECK(throws<std::invalid_argument>([] { const BouncedLight wrong({.low = {}, .counts = {1 << 20, 1 << 20, 2}, .apart = 1}); }));
}

}  // namespace

int main() {
    test_tree();
    Jobs jobs;
    test_room(jobs);
    test_white_room(jobs);
    test_room_beside_sun(jobs);
    test_lamp(jobs);
    test_lamp_behind_wall(jobs);
    test_open(jobs);
    test_street(jobs);
    test_edge(jobs, 5);
    test_edge(jobs, 4);
    test_edge_with_something(jobs, true);
    test_edge_with_something(jobs, false);
    test_many_lamps(jobs);
    test_wrong();
    std::println("ok");
}
