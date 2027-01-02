// Walls between the probes: in a closed room with walls of ten centimetres in full sun it is dark, wherever and however the room stands between the probes, and
// with a door open it is as light as rays that go from wall to wall say.
#include "engine/view/probe_walls.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>
#include <random>
#include <tuple>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/bounced_light.hpp"

using namespace engine;

namespace {

constexpr Vec3 kSize{5.1F, 2.9F, 6.3F};
constexpr float kThick = 0.1F, kBack = 0.5F, kGround = 0.3F;

struct Scene {
    std::vector<Vec3> corners, normals;
    std::vector<float> back;  // how much each triangle throws back
    TriangleTree tree;
    BouncedLight light;
    Quat turn;
    Vec3 middle;

    void box(Vec3 low, Vec3 high, float throws_back, bool turns) {
        Shape shape;
        for (int i = 0; i < 8; ++i) {
            const Vec3 at{(i & 1) != 0 ? high.x : low.x, (i & 2) != 0 ? high.y : low.y, (i & 4) != 0 ? high.z : low.z};
            shape.corners.push_back({.at = turns ? middle + turned(turn, at - kSize * 0.5F) : at});
        }
        shape.triangles = {0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6};
        for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
            const Vec3 a = shape.corners[shape.triangles[i]].at, b = shape.corners[shape.triangles[i + 1]].at, c = shape.corners[shape.triangles[i + 2]].at;
            corners.insert(corners.end(), {a, b, c});
            normals.push_back(unit(cross(b - a, c - a)));
            back.push_back(throws_back);
        }
        light.add(shape, {}, {throws_back, throws_back, throws_back});
    }

    Scene(const ProbeBox& probes, int variant, bool door) : light(probes), turn(turn_about({0, 1, 0}, variant < 3 ? 0.0F : 0.35F * static_cast<float>(variant - 2))) {
        middle = kSize * 0.5F + Vec3{0.37F * static_cast<float>(variant), kThick, 0.61F * static_cast<float>(variant)};
        box({-60, -1, -60}, {60, 0, 60}, kGround, false);
        const Vec3 a{-kThick, -kThick, -kThick}, b = kSize + Vec3{kThick, kThick, kThick};
        box({a.x, a.y + 0.001F, a.z}, {b.x, 0, b.z}, kBack, true);
        box({a.x, kSize.y, a.z}, b, kBack, true);
        box({a.x, 0, a.z}, {0, kSize.y, b.z}, kBack, true);
        box({kSize.x, 0, a.z}, {b.x, kSize.y, b.z}, kBack, true);
        box({0, 0, kSize.z}, {kSize.x, kSize.y, b.z}, kBack, true);
        if (door) {
            box({0, 0, a.z}, {2, kSize.y, 0}, kBack, true);
            box({3, 0, a.z}, {kSize.x, kSize.y, 0}, kBack, true);
            box({2, 2.1F, a.z}, {3, kSize.y, 0}, kBack, true);
        } else {
            box({0, 0, a.z}, {kSize.x, kSize.y, 0}, kBack, true);
        }
        tree = TriangleTree(corners);
    }
};

struct Point {
    Vec3 at, normal;
};
// On every wall of the room, no nearer to its edges than that.
std::vector<Point> points(const Scene& scene, float from_edge) {
    std::vector<Point> all;
    for (std::size_t side = 0; side < 6; ++side) {
        const std::size_t axis = side / 2, other = (axis + 1) % 3, third = (axis + 2) % 3;
        const std::array<float, 3> size{kSize.x, kSize.y, kSize.z};
        constexpr int kSteps = 6;
        for (int i = 0; i < kSteps * kSteps; ++i) {
            const auto at = [&](int step, std::size_t along) { return from_edge + (size[along] - 2 * from_edge) * static_cast<float>(step) / (kSteps - 1); };
            std::array<float, 3> place{}, normal{};
            place[axis] = side % 2 == 0 ? 0 : size[axis], normal[axis] = side % 2 == 0 ? 1.0F : -1.0F;
            place[other] = at(i % kSteps, other), place[third] = at(i / kSteps, third);
            if (axis == 2 && side % 2 == 0 && place[0] > 1.9F && place[0] < 3.1F && place[1] < 2.2F) {
                continue;  // where the door may be
            }
            all.push_back({scene.middle + turned(scene.turn, Vec3{place[0], place[1], place[2]} - kSize * 0.5F), turned(scene.turn, {normal[0], normal[1], normal[2]})});
        }
    }
    return all;
}

// The light from around that arrives there, found by following many rays from wall to wall.
float truth(const Scene& scene, const Daylight& day, const Point& point, unsigned seed) {
    constexpr int kPaths = 6000, kMost = 16;
    std::minstd_rand random(seed + 1);
    std::uniform_real_distribution<float> any(0, 1);
    double sum = 0;
    for (int i = 0; i < kPaths; ++i) {
        Vec3 at = point.at, normal = point.normal;
        float left = 1;
        for (int step = 0; step < kMost; ++step) {
            const Vec3 right = unit(cross(normal, std::abs(normal.x) < 0.5F ? Vec3{1, 0, 0} : Vec3{0, 1, 0})), up = cross(normal, right);
            const float part = step == 0 ? (static_cast<float>(i) + any(random)) / kPaths : any(random), round = step == 0 ? static_cast<float>(i) * 2.39996323F : 2 * std::numbers::pi_v<float> * any(random);
            const Vec3 way = right * (std::sqrt(part) * std::cos(round)) + up * (std::sqrt(part) * std::sin(round)) + normal * std::sqrt(std::max(1 - part, 0.0F));
            const TriangleTree::Hit hit = scene.tree.first(at + normal * 0.0005F, way, 1000);
            if (hit.which == TriangleTree::kNone) {
                const float open = std::max(way.y, 0.0F);
                sum += static_cast<double>(left * (cloudy_sky_towards(day, {way.x, open, way.z}).y * open + day.sky_light[3].y * (1 - open)));
                break;
            }
            at = at + normal * 0.0005F + way * hit.far, normal = scene.normals[hit.which];
            if (dot(normal, way) > 0) {
                break;
            }
            left *= scene.back[hit.which];
            if (const float leans = dot(normal, day.to_sun); leans > 0 && !scene.tree.any(at + normal * 0.002F, day.to_sun, 1000)) {
                sum += static_cast<double>(left * day.sun_light.y * leans);
            }
        }
    }
    return static_cast<float>(sum / kPaths);
}

void test_closed_room(Jobs& jobs) {
    const Daylight& day = afternoon();
    double most = 0, without = 0;
    for (int variant = 0; variant < 6; ++variant) {
        Scene scene({.low = {-6.5, 0.5, -6.5}, .counts = {11, 3, 11}, .apart = 2}, variant, false);
        const double outside = static_cast<double>(light_on(scene.light.under(day, jobs), day, {20, 0, 20}, {0, 1, 0}).y + day.sun_light.y * day.to_sun.y);
        for (const bool heeds : {true, false}) {
            scene.light.heed_walls(heeds);
            const LightProbes probes = scene.light.under(day, jobs);
            for (const float from_edge : {0.01F, 0.1F, 0.7F}) {
                for (const Point& point : points(scene, from_edge)) {
                    double& worst = heeds ? most : without;
                    const double here = static_cast<double>(light_on(probes, day, Place{} + point.at, point.normal).y) / outside;
                    worst = std::max(worst, here);
                }
            }
        }
    }
    std::println("in closed rooms there is at most {:.4f} % of the light outside; {:.1f} % if walls are not heeded", most * 100, without * 100);
    CHECK(most < 0.001);
    CHECK(without > 0.1);  // or this test shows nothing
}

void test_open_door(Jobs& jobs) {
    const Daylight& day = afternoon();
    for (const int variant : {0, 1, 4}) {
        for (const float apart : {2.0F, 1.0F, 0.5F}) {
            const auto many = [&](float metres) { return static_cast<std::int32_t>(metres / apart) + 1; };
            Scene scene({.low = {-6.5, std::min(0.5, static_cast<double>(apart) / 2), -6.5}, .counts = {many(20), many(4), many(20)}, .apart = apart}, variant, true);
            const LightProbes probes = scene.light.under(day, jobs);
            const std::vector<Point> where = points(scene, 0.8F);
            std::vector<double> found(where.size()), should(where.size());
            jobs.for_each(where.size(), [&](std::size_t i) {
                found[i] = static_cast<double>(light_on(probes, day, Place{} + where[i].at, where[i].normal).y), should[i] = static_cast<double>(truth(scene, day, where[i], static_cast<unsigned>(i)));
            });
            double sum = 0, all = 0, off = 0;
            for (std::size_t i = 0; i < where.size(); ++i) {
                sum += found[i], all += should[i], off += std::abs(found[i] - should[i]);
            }
            std::println("room {} with a door, probes {} m apart: {:+.1f} % of the light on its walls, {:.1f} % at a single place", variant, apart, 100 * (sum / all - 1), 100 * off / all);
            // Two metres apart is too far for a door of one: how good it is depends on where they happen to lie. The nearer they are, the better: what is too much comes from the last
            // probe before a wall, which is nearer to the door than the wall is.
            CHECK(apart > 1 || std::abs(sum / all - 1) < (apart == 1 ? 0.15 : 0.11));
        }
    }
}

// Something small is no wall, and a wall that stands for itself keeps nothing away from a place that sees both sides of it.
void test_what_is_a_wall(Jobs& jobs) {
    const auto alive = [](std::size_t) { return true; };
    const auto quad = [](Vec3 low, Vec3 right, Vec3 up) { return std::vector<Vec3>{low, low + right, low + right + up, low, low + right + up, low + up}; };
    CHECK(ProbeWalls({}, {3, 3, 3}, 1, quad({0.5F, 0.4F, 0.4F}, {0, 0.2F, 0}, {0, 0, 0.2F}), alive, jobs).cuts().empty());
    const std::vector<Vec3> wall = quad({0.5F, -1, -1}, {0, 4, 0}, {0, 0, 4});  // seen from +x
    const ProbeWalls walls({}, {3, 3, 3}, 1, wall, alive, jobs);
    const ProbeShares* const before = walls.shares({0, 0, 0}, {0.52F, 0.5F, 0.5F});
    CHECK(before != nullptr && walls.shares({1, 0, 0}, {0.5F, 0.5F, 0.5F}) == nullptr);
    if (before != nullptr) {
        for (std::size_t k = 0; k < 8; ++k) {
            CHECK((*before)[k] == (k % 2 == 1 ? 1.0F : 0.0F));
        }
    }
}

// A floor as a model may have it, of ten thousand triangles in each cube, is as good as one of two, and takes no time worth naming.
void test_fine_floor(Jobs& jobs) {
    const auto alive = [](std::size_t) { return true; };
    const auto floor_and_wall = [](int parts) {
        std::vector<Vec3> corners;
        const float step = 4.0F / static_cast<float>(parts);
        for (int i = 0; i < parts * parts; ++i) {
            const Vec3 at{static_cast<float>(i % parts) * step, 0.4F, static_cast<float>(i / parts) * step}, x{step, 0, 0}, z{0, 0, step};
            corners.insert(corners.end(), {at, at + z, at + x + z, at, at + x + z, at + x});
        }
        for (const auto& [x, a, b] : {std::tuple{1.45F, Vec3{0, 0, 4}, Vec3{0, 4, 0}}, {1.5F, Vec3{0, 4, 0}, Vec3{0, 0, 4}}}) {  // one of its two faces looks to each side
            const Vec3 at{x, 0, 0};
            corners.insert(corners.end(), {at, at + a, at + a + b, at, at + a + b, at + b});
        }
        return corners;
    };
    const ProbeWalls plain({}, {5, 3, 5}, 1, floor_and_wall(1), alive, jobs);
    const std::vector<Vec3> many = floor_and_wall(284);
    Jobs alone(1);
    const Stopwatch since;
    const ProbeWalls fine({}, {5, 3, 5}, 1, many, alive, alone);
    const double took = since.seconds();
    double apart = 0;
    for (int i = 0; i < 4000; ++i) {
        const auto part = [&](int by) { return (static_cast<float>(i * by % 4001) + 0.5F) / 4001; };
        const Vec3 at{4 * part(1), 0.42F + 1.5F * part(17), 4 * part(331)};
        const Int3 cube{static_cast<std::int32_t>(at.x), static_cast<std::int32_t>(at.y), static_cast<std::int32_t>(at.z)};
        const Vec3 in = at - Vec3{static_cast<float>(cube.x), static_cast<float>(cube.y), static_cast<float>(cube.z)};
        if (at.x > 1.44F && at.x < 1.51F) {
            continue;
        }
        const ProbeShares *const a = plain.shares(cube, in), *const b = fine.shares(cube, in);
        for (std::size_t k = 0; k < 8; ++k) {
            apart = std::max(apart, static_cast<double>(std::abs((a == nullptr ? 1 : (*a)[k]) - (b == nullptr ? 1 : (*b)[k]))));
        }
    }
    std::println("a floor of {} triangles, {} in a cube: {:.0f} ms with one thread, {} cuts where the plain one has {}, shares at most {:.2f} apart", many.size() / 3, many.size() / 48, took * 1000, fine.cuts().size(), plain.cuts().size(), apart);
    CHECK(took < (kWatched ? 60 : 3) && apart < 0.1);
}

// A town with walls in every cube is more than the card should get: what it gets has an end, and is the same with any number of threads.
void test_too_many(Jobs& jobs) {
    std::vector<Vec3> corners;
    constexpr int kAcross = 30;
    for (int i = 0; i < kAcross; ++i) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const auto turned_to = [&](float x, float y, float z) { return axis == 0 ? Vec3{x, y, z} : axis == 1 ? Vec3{z, x, y} : Vec3{y, z, x}; };
            const float at = static_cast<float>(i) + 0.3F + 0.1F * static_cast<float>(axis), end = kAcross;
            const Vec3 a = turned_to(at, 0, 0), b = turned_to(at, end, 0), c = turned_to(at, end, end), d = turned_to(at, 0, end);
            corners.insert(corners.end(), {a, b, c, a, c, d, a, c, b, a, d, c});
        }
    }
    const auto alive = [](std::size_t) { return true; };
    Jobs alone(1);
    const ProbeWalls walls({}, {kAcross + 1, kAcross + 1, kAcross + 1}, 1, corners, alive, jobs), by_one({}, {kAcross + 1, kAcross + 1, kAcross + 1}, 1, corners, alive, alone);
    const auto cut = std::ranges::count_if(walls.cubes(), [](std::int32_t cube) { return cube != ProbeWalls::kWhole; });
    std::println("{} cubes with three walls each: {} are cut, into {} pieces", walls.cubes().size(), cut, walls.pieces().size());
    CHECK(walls.pieces().size() <= ProbeWalls::kMostPieces && walls.pieces().size() > ProbeWalls::kMostPieces * 9 / 10);
    CHECK(std::ranges::equal(walls.cubes(), by_one.cubes()) && std::ranges::equal(walls.pieces(), by_one.pieces()));
}

// Somebody walks over a floor, past the end of a free wall and from cube to cube. Right at the wall the light jumps, as it should; but the cut along it goes on to the end of its
// cube, and there it jumps in free air. How much from one centimetre to the next, and for how long.
void test_steps(Jobs& jobs) {
    const Daylight& day = afternoon();
    BouncedLight light({.low = {-8, 0.5, -8}, .counts = {9, 3, 9}, .apart = 2});
    const auto add = [&](Vec3 low, Vec3 high, Vec3 colour) {
        Shape shape;
        for (int i = 0; i < 8; ++i) {
            shape.corners.push_back({.at = {(i & 1) != 0 ? high.x : low.x, (i & 2) != 0 ? high.y : low.y, (i & 4) != 0 ? high.z : low.z}});
        }
        shape.triangles = {0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6};
        light.add(shape, {}, colour);
    };
    constexpr double kFace = 0.6, kEnd = 0.7;
    add({-60, -1, -60}, {60, 0, 60}, {0.3F, 0.3F, 0.3F});
    add({static_cast<float>(kFace), 0, -7}, {0.7F, 3, static_cast<float>(kEnd)}, {0.6F, 0.5F, 0.4F});  // it ends in the middle of a cube
    const LightProbes probes = light.under(day, jobs);
    std::vector<double> steps;
    constexpr double kStep = 0.01;
    for (int line = 0; line < 140; ++line) {
        for (int i = 0; i < 1400; ++i) {
            for (const bool turned : {false, true}) {
                const double along = -7 + kStep * i, other = -7 + 0.1 * line;
                const Place a = turned ? Place{other, 0, along} : Place{along, 0, other}, b = a + (turned ? Vec3{0, 0, 0.01F} : Vec3{0.01F, 0, 0});
                if (a.z < kEnd + 2 * kStep && b.x > kFace - 2 * kStep && a.x < kFace + 0.12) {
                    continue;  // through the wall itself
                }
                const double here = static_cast<double>(light_on(probes, day, a, {0, 1, 0}).y), next = static_cast<double>(light_on(probes, day, b, {0, 1, 0}).y);
                steps.push_back(std::abs(next - here) / std::min(here, next));
            }
        }
    }
    std::ranges::sort(steps);
    const auto over = [&](double limit) { return static_cast<long>(steps.end() - std::ranges::lower_bound(steps, limit)); };
    std::println("over a floor with a free wall, from one centimetre to the next: at most {:.1f} %; of {} steps {} are over 2 %, {} over 5 %", steps.back() * 100, steps.size(), over(0.02), over(0.05));
    CHECK(steps.back() < 0.15 && over(0.02) < 60);
}

}  // namespace

int main() {
    Jobs jobs;
    test_what_is_a_wall(jobs);
    test_closed_room(jobs);
    test_open_door(jobs);
    test_fine_floor(jobs);
    test_too_many(jobs);
    test_steps(jobs);
    std::println("ok");
}
