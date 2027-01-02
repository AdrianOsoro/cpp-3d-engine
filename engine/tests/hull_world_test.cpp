// Hulls as bodies: crates that are hulls fall, slide and stand as crates that are boxes; stones come to rest in a heap and on each other; fast ones stop at walls.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <memory>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;
using Shared = std::shared_ptr<const Hull>;

struct Chance {
    Dice dice;
    float some(float low, float high) { return low + (high - low) * (static_cast<float>(dice.next(1'000'001)) / 1'000'000); }
    Vec3 in_box() { return {some(-1, 1), some(-1, 1), some(-1, 1)}; }
    Quat turn() { return evened(Quat{some(-1, 1), some(-1, 1), some(-1, 1), some(-1, 1) + 0.01f}); }
};

Shared box_hull(Vec3 half) {
    std::vector<Vec3> p;
    for (int i = 0; i < 8; ++i) {
        p.push_back({i % 2 == 0 ? -half.x : half.x, i / 2 % 2 == 0 ? -half.y : half.y, i / 4 == 0 ? -half.z : half.z});
    }
    return std::make_shared<const Hull>(p);
}
Shared stone(Chance& chance, float size, int most = 24) {
    std::vector<Vec3> p;
    const Vec3 wide{chance.some(0.6f, 1) * size, chance.some(0.6f, 1) * size, chance.some(0.6f, 1) * size};
    while (static_cast<int>(p.size()) < 3 * most) {
        if (const Vec3 v = chance.in_box(); dot(v, v) < 1 && dot(v, v) > 0.01f) {
            const Vec3 on = unit(v);
            p.push_back({on.x * wide.x, on.y * wide.y, on.z * wide.z});
        }
    }
    return std::make_shared<const Hull>(p, most);
}
BodyId floor_of(World& world) { return world.add({.solid = {.half = {100, 1, 100}}, .where = {{0, -1, 0}, {}}, .density = 0}); }

// As a hull the same crate lies along other axes, so its place is that of the hull's own.
BodyId crate(World& world, Vec3 half, const Transform& where, bool is_hull, Vec3 velocity = {}, float friction = 0.6f) {
    Setup s{.solid = {.half = half}, .where = where, .velocity = velocity, .density = 500, .friction = friction};
    if (is_hull) {
        s.hull = box_hull(half);
        s.where.turn = where.turn * back(s.hull->lies().turn);
    }
    return world.add(s);
}

// How a crate goes as a hull and as a box: thrown along the floor, down a slope, and ten on each other.
void test_as_box() {
    std::array<std::array<double, 3>, 2> ends{};
    for (const bool is_hull : {false, true}) {
        std::array<double, 3>& end = ends[is_hull ? 1 : 0];
        World world;
        floor_of(world);
        const BodyId slid = crate(world, {0.3f, 0.25f, 0.4f}, {{0, 0.25, 0}, {}}, is_hull, {6, 0, 0}, 0.5f);
        std::vector<BodyId> tower;
        for (int i = 0; i < 10; ++i) {
            tower.push_back(crate(world, {0.25f, 0.25f, 0.25f}, {{0, 0.25 + 0.5 * i, 20}, {}}, is_hull));
        }
        for (int i = 0; i < 300; ++i) {
            world.step(kStep);
        }
        end[0] = world.where(slid).at.x, end[1] = world.where(tower.back()).at.y;
        double aside = 0;
        for (const BodyId id : tower) {
            aside = std::max({aside, std::abs(world.where(id).at.x), std::abs(world.where(id).at.z - 20)});
        }
        end[2] = aside;
        std::println("{}: slides {:.4f} m, the tenth crate stands at {:.4f} m and the tower {:.2g} m aside; {} awake", is_hull ? "hulls" : "boxes", end[0], end[1], end[2], world.awake());
        CHECK(world.awake() == 0 && aside < 0.002);
    }
    CHECK(std::abs(ends[0][0] - ends[1][0]) < 0.01 && std::abs(ends[0][1] - ends[1][1]) < 0.001);
}

// How deep the deepest two are in each other.
double deepest(const World& world, const std::vector<BodyId>& all, const std::vector<Shared>& hulls) {
    double most = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        for (std::size_t k = i + 1; k < all.size(); ++k) {
            const Touch t = touch(solid_of(*hulls[i]), world.where(all[i]).turn, solid_of(*hulls[k]), world.where(all[k]).turn, world.where(all[k]).at - world.where(all[i]).at, 0);
            for (int n = 0; n < t.count; ++n) {
                most = std::max(most, -static_cast<double>(t.point[static_cast<std::size_t>(n)].gap));
            }
        }
    }
    return most;
}

// 200 stones, balls and crates between them, fall into a pit: all come to rest, none is in another, none has got out through a wall.
std::vector<Transform> heap(Jobs* jobs, bool says) {
    Chance chance;
    World world;
    floor_of(world);
    for (const float side : {-1.0f, 1.0f}) {
        world.add({.solid = {.half = {0.5f, 10, 3}}, .where = {{static_cast<double>(side) * 2.5, 10, 0}, {}}, .density = 0});
        world.add({.solid = {.half = {3, 10, 0.5f}}, .where = {{0, 10, static_cast<double>(side) * 2.5}, {}}, .density = 0});
    }
    std::vector<BodyId> all, stones;
    std::vector<Shared> hulls;
    for (int i = 0; i < 200; ++i) {
        Setup s{.where = {{static_cast<double>(chance.some(-1.4f, 1.4f)), 0.6 + 0.12 * i, static_cast<double>(chance.some(-1.4f, 1.4f))}, chance.turn()}, .density = 2000};
        if (i % 5 == 3) {
            s.solid = {.half = {0.2f, 0.3f, 0.25f}};
        } else if (i % 5 == 4) {
            s.solid = i % 2 == 0 ? Solid{.shape = Shape::ball, .half = {0.25f, 0, 0}} : Solid{.shape = Shape::capsule, .half = {0.15f, 0.2f, 0}};
        } else {
            s.hull = stone(chance, 0.35f, 8 + i % 25);
            hulls.push_back(s.hull);
        }
        all.push_back(world.add(s));
        if (s.hull) {
            stones.push_back(all.back());
        }
    }
    double longest = 0, took = 0;
    int steps = 0;
    for (; steps < (kWatched ? 400 : 1800) && (steps < 60 || world.awake() > 0); ++steps) {
        const auto began = std::chrono::steady_clock::now();
        world.step(kStep, jobs);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        longest = std::max(longest, ms), took += ms;
    }
    std::vector<Transform> where;
    for (const BodyId id : all) {
        where.push_back(world.where(id));
        const Place at = where.back().at;
        CHECK(at.y > 0.05 && std::abs(at.x) < 2 && std::abs(at.z) < 2);
    }
    if (says) {
        const double deep = deepest(world, stones, hulls);
        std::println("a heap of 200, 120 of them stones: {} awake after {} steps, the deepest two stones {:.1f} mm in each other; {:.2f} ms a step, at most {:.2f}", world.awake(), steps, 1000 * deep, took / steps, longest);
        CHECK(deep < 0.02 && (kWatched || world.awake() == 0));
    }
    return where;
}

void test_heap() {
    const std::vector<Transform> one = heap(nullptr, true);
    Jobs jobs(8);
    const std::vector<Transform> other = heap(&jobs, false);
    for (std::size_t i = 0; i < one.size(); ++i) {
        CHECK(one[i].at == other[i].at && one[i].turn == other[i].turn);
    }
}

// Six flat stones on each other, each with eight corners above and below.
void test_stack() {
    std::vector<Vec3> p;
    for (int i = 0; i < 8; ++i) {
        const Vec3 way = turned(turn_about({0, 1, 0}, 0.7853982f * static_cast<float>(i)), {1, 0, 0});
        p.push_back(way * 0.5f + Vec3{0, 0.12f, 0}), p.push_back(way * 0.45f - Vec3{0, 0.12f, 0});
    }
    const auto flat = std::make_shared<const Hull>(p);
    const Quat lies = flat->lies().turn;
    World world;
    floor_of(world);
    std::vector<BodyId> all;
    std::vector<double> began;
    const Vec3 up = turned(back(lies), flat->lies().at * -1);
    for (int i = 0; i < 6; ++i) {
        began.push_back(0.12 + 0.24 * i + static_cast<double>(up.y));
        all.push_back(world.add({.where = {{0, began.back(), 0}, turn_about({0, 1, 0}, 0.3f * static_cast<float>(i)) * back(lies)}, .density = 2500, .hull = flat}));
    }
    for (int i = 0; i < 600; ++i) {
        world.step(kStep);
    }
    double aside = 0, sinks = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Place at = world.where(all[i]).at;
        aside = std::max({aside, std::abs(at.x), std::abs(at.z)}), sinks = std::max(sinks, std::abs(at.y - began[i]));
    }
    std::println("six flat stones on each other: {:.2f} mm aside and {:.2f} mm lower after 10 s, {} awake", 1000 * aside, 1000 * sinks, world.awake());
    CHECK(aside < 0.005 && sinks < 0.02 && world.awake() == 0);
}

// Three broken slabs on each other, no two corners alike, each lying on nine of them: they must not tip from one four to the next and creep.
void test_slabs() {
    Chance chance;
    double creeps = 0;
    for (int pile = 0; pile < (kWatched ? 3 : 12); ++pile) {
        World world;
        floor_of(world);
        std::vector<BodyId> all;
        std::vector<Place> began;
        for (int i = 0; i < 3; ++i) {
            std::vector<Vec3> p;
            for (int k = 0; k < 9; ++k) {
                const Vec3 side = turned(turn_about({0, 1, 0}, 0.6981317f * static_cast<float>(k)), {chance.some(0.75f, 1), 0, 0});
                p.push_back({side.x, -0.15f, side.z * 0.7f}), p.push_back({side.x * 0.96f, 0.15f, side.z * 0.67f});
            }
            const auto hull = std::make_shared<const Hull>(p);
            const Quat turn = turn_about({0, 1, 0}, 1.7f * static_cast<float>(i)) * back(hull->lies().turn);
            began.push_back(Place{0, 0.15 + 0.3 * i, 0} + turned(turn, hull->lies().at) * -1);
            all.push_back(world.add({.where = {began.back(), turn}, .density = 2600, .friction = 0.7f, .hull = hull}));
        }
        for (int i = 0; i < 300; ++i) {
            world.step(kStep);
        }
        for (std::size_t i = 0; i < all.size(); ++i) {
            const Vec3 off = world.where(all[i]).at - began[i];
            creeps = std::max(creeps, static_cast<double>(std::hypot(off.x, off.z)));
        }
        CHECK(world.awake() == 0);
    }
    std::println("piles of three broken slabs: all asleep after 5 s, and at most {:.2f} mm aside", 1000 * creeps);
    CHECK(creeps < 0.002);
}

// At 100 m/s against a wall of 10 cm, which is a box or a hull itself, and against another stone. None is ever on the other side.
void test_fast() {
    Chance chance;
    int through = 0;
    double back_at = 0;
    for (int i = 0; i < 300; ++i) {
        World world{{.gravity = {}}};
        const Vec3 half{0.05f, 2, 2};
        Setup wall{.solid = {.half = half}, .where = {{5, 0, 0}, {}}, .density = 0};
        if (i % 2 == 0) {
            wall.hull = box_hull(half), wall.where.turn = back(wall.hull->lies().turn);
        }
        world.add(wall);
        const float fast = 100 * chance.some(0.5f, 1);
        const BodyId id = world.add({.where = {{static_cast<double>(chance.some(-1, 1)), 0, 0}, chance.turn()}, .velocity = {fast, chance.some(-3, 3), chance.some(-3, 3)}, .spin = chance.in_box() * 10, .density = 2500, .hull = stone(chance, 0.15f)});
        double farthest = -10;
        for (int k = 0; k < 30; ++k) {
            world.step(kStep);
            farthest = std::max(farthest, world.where(id).at.x);
        }
        through += farthest > 4.95 ? 1 : 0;
        back_at = std::max(back_at, farthest);
    }
    std::println("at 50 to 100 m/s: {} of 300 stones on the wrong side of a wall, none of them came nearer to its middle than {:.3f} m", through, 5 - back_at);
    CHECK(through == 0);
    for (const int kind : {0, 1, 2}) {  // two that fly at each other, 5 cm aside at most: boxes, hulls of the same corners, and stones
        int hits = 0;
        double deep = 0;
        float least = 1000;
        for (int i = 0; i < 300; ++i) {
            World world{{.gravity = {}}};
            const Vec3 half{0.15f, 0.12f, 0.17f};
            const auto put = [&](float from, float aside) {
                Setup s{.where = {{static_cast<double>(from), static_cast<double>(aside), 0}, chance.turn()}, .velocity = {from < 0 ? 50.0f : -50.0f, 0, 0}, .density = 2500};
                s.solid.half = half;
                s.hull = kind == 0 ? nullptr : kind == 1 ? box_hull(half) : stone(chance, 0.2f);
                return std::pair{world.add(s), s};
            };
            const auto [a, as] = put(-3, 0);
            const auto [b, bs] = put(3 + chance.some(0, 1), chance.some(-0.05f, 0.05f));
            const auto solid = [](const Setup& s) { return s.hull ? solid_of(*s.hull) : s.solid; };
            for (int k = 0; k < 10; ++k) {
                world.step(kStep);
                const Touch t = touch(solid(as), world.where(a).turn, solid(bs), world.where(b).turn, world.where(b).at - world.where(a).at, 0);
                for (int n = 0; n < t.count; ++n) {
                    deep = std::max(deep, -static_cast<double>(t.point[static_cast<std::size_t>(n)].gap));
                }
            }
            const float changed = length(world.velocity(a) - as.velocity);
            least = std::min(least, changed), hits += changed > 1 ? 1 : 0;
        }
        std::println("two {} that fly at each other with 100 m/s: {} of 300 met, the least changed by {:.1f} m/s; {:.0f} mm in each other at most", kind == 0 ? "boxes" : kind == 1 ? "boxes as hulls" : "stones", hits, least, 1000 * deep);
        CHECK(hits == 300);
    }
}

// Past the edge of a blade and the point of a needle, so near that only what grew a spike there could be in the way.
void test_passes_by() {
    double off = 0;
    for (const bool needle : {false, true}) {
        for (const float half_angle : {0.03f, 0.087f, 0.2f}) {
            const float wide = 2 * std::tan(half_angle);  // at its back, 2 m behind the edge
            std::vector<Vec3> p{{2, 0, needle ? 0 : -1.0f}};
            if (!needle) {
                p.push_back({2, 0, 1});
            }
            for (const float z : {-1.0f, 1.0f}) {
                p.push_back({0, -wide, needle ? z * wide : z}), p.push_back({0, wide, needle ? z * wide : z});
            }
            const auto hull = std::make_shared<const Hull>(p);
            const Vec3 middle = hull->lies().at;
            World world{{.gravity = {}}};
            world.add({.where = {{-static_cast<double>(middle.x), -static_cast<double>(middle.y), -static_cast<double>(middle.z)}, back(hull->lies().turn)}, .density = 0, .hull = hull});
            const Place tip = world.where(BodyId{0, 0}).at + turned(back(hull->lies().turn), hull->lies().put({2, 0, 0}));
            const BodyId ball = world.add({.solid = {.shape = Shape::ball, .half = {0.5f, 0, 0}}, .where = {tip + Vec3{0.8f, -3, 0}, {}}, .velocity = {0, 30, 0}});
            for (int i = 0; i < 12; ++i) {
                world.step(kStep);
            }
            off = std::max(off, static_cast<double>(length(world.where(ball).at - (tip + Vec3{0.8f, 3, 0}))));
        }
    }
    std::println("a ball that passes 30 cm in front of a blade or a needle at 30 m/s: {:.2g} m off its way", off);
    CHECK(off < 1e-3);
}

// What a box needs to be asked as a hull is there before the first step: within a step nobody asks for memory.
void test_no_memory() {
    World world;
    const Shared hull = box_hull({0.5f, 0.5f, 0.5f});
    world.add({.density = 500, .hull = hull});
    heap::Meter meter;
    const Touch t = touch(Solid{}, {}, solid_of(*hull), {}, {0, 0.9f, 0}, 0);
    const heap::Count asked = meter.next_frame();
    CHECK(t.count > 0 && asked.asked == 0);
}

// Lines, balls and shapes that ask the world find hulls; a whole may have them as limbs; and who gives a hull that nobody keeps is told so.
void test_asked() {
    World world;
    const Shared hull = box_hull({0.5f, 1, 0.25f});
    const BodyId id = world.add({.where = {{300'000, 5, 0}, back(hull->lies().turn)}, .density = 500, .hull = hull});
    const std::optional<Met> line = world.first_on({300'000, 10, 0}, {0, -10, 0}, 0), ball = world.first_on({300'000, 10, 0}, {0, -10, 0}, 0.5f);
    CHECK(line && line->body.slot == id.slot && std::abs(line->part - 0.4f) < 1e-6f && std::abs(line->out.y - 1) < 1e-6f);
    CHECK(ball && ball->body.slot == id.slot && std::abs(ball->part - 0.35f) < 1e-6f);
    std::vector<Meeting> met;
    world.meet(solid_of(*hull), {{300'000, 6.99, 0}, back(hull->lies().turn)}, 0, met);
    CHECK(met.size() == 4 && std::ranges::all_of(met, [](const Meeting& m) { return std::abs(m.gap + 0.01f) < 1e-5f && m.away.y > 0.999f; }));
    std::vector<Standing> near;
    world.around({300'000, 5, 0}, 1, near);
    CHECK(near.size() == 1 && near[0].solid.shape == Shape::hull && near[0].solid.hull == hull.get() && near[0].reach == hull->reach());
    CHECK(throws<std::invalid_argument>([&] { world.add({.solid = solid_of(*hull)}); }));
    const std::array<Setup, 2> both{Setup{.where = {{0, 1, 0}, back(hull->lies().turn)}, .density = 500, .hull = hull}, Setup{.where = {{2, 1, 0}, back(hull->lies().turn)}, .density = 500, .hull = hull}};
    floor_of(world);
    const BodyId whole = world.add_whole(both);
    for (int i = 0; i < 200; ++i) {
        world.step(kStep);
    }
    CHECK(world.asleep(whole) && std::abs(world.where(world.limb(whole, 1)).at.y - 1) < 0.01);
    CHECK(hull.use_count() == 1 + 1 + 2 + 2);  // here, the one that fell, the whole's two, and the two in `both`
    world.remove(whole), world.remove(id);
    CHECK(hull.use_count() == 1 + 2);
}

void bench() {
    for (const int corners : {0, 8, 16, 32}) {
        Chance chance;
        World world;
        floor_of(world);
        for (int i = 0; i < 1000; ++i) {
            Setup s{.solid = {.half = {0.25f, 0.25f, 0.25f}}, .where = {{1.0 * (i % 10), 0.5 + 0.7 * (i / 100), 1.0 * (i / 10 % 10)}, chance.turn()}, .sleeps = false};
            if (corners > 0) {
                s.hull = corners == 8 ? box_hull({0.25f, 0.25f, 0.25f}) : stone(chance, 0.33f, corners);
            }
            world.add(s);
        }
        for (int i = 0; i < 240; ++i) {
            world.step(kStep);
        }
        const auto began = std::chrono::steady_clock::now();
        for (int i = 0; i < 120; ++i) {
            world.step(kStep);
        }
        std::println("a heap of 1000 {}: {:.2f} ms a step on one thread", corners == 0 ? "boxes" : std::format("hulls of {} corners", corners), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count() / 120);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "bench") {
        bench();
        return 0;
    }
    test_no_memory();  // the first of all, for it is about what happens the first time
    test_as_box();
    test_passes_by();
    test_asked();
    test_stack();
    test_slabs();
    test_fast();
    test_heap();
}
