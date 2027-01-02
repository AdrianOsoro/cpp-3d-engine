// Walls between the probes: in a closed room with walls of ten centimetres in full sun it is dark, wherever and however the room stands between the probes, and
// with a door open it is as light as rays that go from wall to wall say.
#include "engine/view/probe_walls.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>
#include <random>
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
        for (const float apart : {2.0F, 1.0F}) {
            const auto many = [&](float metres) { return static_cast<std::int32_t>(metres / apart) + 1; };
            Scene scene({.low = {-6.5, 0.5, -6.5}, .counts = {many(20), many(4), many(20)}, .apart = apart}, variant, true);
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
            CHECK(apart > 1 || std::abs(sum / all - 1) < 0.1);  // two metres apart is too far for a door of one: how good it is depends on where they happen to lie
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

}  // namespace

int main() {
    Jobs jobs;
    test_what_is_a_wall(jobs);
    test_closed_room(jobs);
    test_open_door(jobs);
    std::println("ok");
}
