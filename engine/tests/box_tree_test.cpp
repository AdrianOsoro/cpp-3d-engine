// The tree of boxes finds what looking at every one finds, whatever comes, goes and moves; and it stays shallow.
#include "engine/rigid/world/box_tree.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

struct One {
    Place low, high;
    bool there = false;
};

struct Many {
    Dice dice;
    BoxTree tree;
    std::vector<One> all;
    double from_home = 0;

    double between(double low, double high) { return low + (high - low) * dice.next(100000) / 100000; }
    void put(std::uint32_t what, double wide) {
        const Place at{from_home + between(-wide, wide), between(-wide, wide), between(-wide, wide)};
        const Vec3 size{static_cast<float>(between(0.1, 3)), static_cast<float>(between(0.1, 3)), static_cast<float>(between(0.1, 3))};
        all[what] = {at, at + size, true};
        tree.put(what, box_round(all[what].low, all[what].high));
    }
};

bool meets(const One& a, const Place& low, const Place& high) {
    return a.there && a.low.x <= high.x && a.high.x >= low.x && a.low.y <= high.y && a.high.y >= low.y && a.low.z <= high.z && a.high.z >= low.z;
}
// Exactly, with doubles.
bool on_way(const One& a, const Place& from, Vec3 way) {
    double enters = 0, leaves = 1;
    const auto axis = [&](double low, double high, double at, double by) {
        if (by == 0) {
            leaves = at < low || at > high ? -1 : leaves;
            return;
        }
        const double one = (low - at) / by, two = (high - at) / by;
        enters = std::max(enters, std::min(one, two)), leaves = std::min(leaves, std::max(one, two));
    };
    axis(a.low.x, a.high.x, from.x, static_cast<double>(way.x)), axis(a.low.y, a.high.y, from.y, static_cast<double>(way.y)), axis(a.low.z, a.high.z, from.z, static_cast<double>(way.z));
    return a.there && enters <= leaves;
}

void compare(Many& many, double wide, int times) {
    std::vector<std::uint8_t> found(many.all.size());
    for (int k = 0; k < times; ++k) {
        const Place at{many.from_home + many.between(-wide, wide), many.between(-wide, wide), many.between(-wide, wide)};
        const Place high = at + Vec3{2, 1, 3};
        std::ranges::fill(found, std::uint8_t{0});
        many.tree.touching(box_round(at, high), [&](std::uint32_t what) { ++found[what]; });
        for (std::size_t i = 0; i < found.size(); ++i) {
            CHECK(found[i] <= 1 && (many.all[i].there || found[i] == 0));
            CHECK(!meets(many.all[i], at, high) || found[i] == 1);
        }
        Vec3 way{static_cast<float>(many.between(-20, 20)), static_cast<float>(many.between(-20, 20)), static_cast<float>(many.between(-20, 20))};
        if (k % 3 == 0) {
            way = k % 2 == 0 ? Vec3{0, way.y, 0} : Vec3{way.x, 0, 0};
        }
        std::ranges::fill(found, std::uint8_t{0});
        many.tree.on_way(at, way, 0, [&](std::uint32_t what) { return ++found[what], 1.0f; });
        for (std::size_t i = 0; i < found.size(); ++i) {
            CHECK(!on_way(many.all[i], at, way) || found[i] == 1);
        }
    }
}

void like_looking_at_all() {
    for (const double from_home : {0.0, 300'000.0}) {
        Many many{.dice = {}, .tree = {}, .all = std::vector<One>(300), .from_home = from_home};
        compare(many, 20, 3);  // nothing there yet
        for (int round = 0; round < 60; ++round) {
            for (int i = 0; i < 40; ++i) {
                const std::uint32_t what = many.dice.next(300);
                if (many.dice.next(3) == 0) {
                    many.tree.take_out(what), many.all[what].there = false;
                } else {
                    many.put(what, 20);
                }
            }
            CHECK(many.tree.size() == static_cast<std::size_t>(std::ranges::count_if(many.all, &One::there)));
            compare(many, 20, 10);
        }
        for (std::uint32_t i = 0; i < 300; ++i) {
            many.tree.take_out(i), many.all[i].there = false;
        }
        CHECK(many.tree.size() == 0 && many.tree.deepest() == 0);
        many.put(7, 20);
        compare(many, 20, 10);
    }
}

// One after another in a row is the worst that can come: without balance it would be a list.
void stays_shallow() {
    BoxTree tree;
    for (std::uint32_t i = 0; i < 4096; ++i) {
        const Place at{i * 1.0, 0, 0};
        tree.put(i, box_round(at, at + Vec3{1, 1, 1}));
    }
    std::printf("4096 in a row are %d deep, 13 is the least\n", tree.deepest());
    CHECK(tree.deepest() <= 30);
}

// What moves a little stays; what has shrunk far gets its small box back.
void moves() {
    BoxTree tree;
    const auto finds = [&](Place at) {
        int found = 0;
        tree.touching(box_round(at, at), [&](std::uint32_t) { ++found; });
        return found == 1;
    };
    tree.put(0, box_round({0, 0, 0}, {1, 1, 1}));
    tree.put(0, box_round({0.05, 0, 0}, {1.05, 1, 1}));
    CHECK(tree.size() == 1 && finds({-0.09, 0.5, 0.5}));  // still the first one
    tree.put(0, box_round({5, 0, 0}, {6, 1, 1}));
    CHECK(!finds({0.5, 0.5, 0.5}) && finds({5.5, 0.5, 0.5}));
    tree.put(0, box_round({5, 0, 0}, {60, 1, 1}));
    CHECK(finds({59, 0.5, 0.5}));
    tree.put(0, box_round({5, 0, 0}, {6, 1, 1}));
    CHECK(!finds({59, 0.5, 0.5}));
}

// It stops where the caller has found something.
void shorter_ways() {
    BoxTree tree;
    for (std::uint32_t i = 0; i < 1000; ++i) {
        const Place at{i * 2.0, 0, 0};
        tree.put(i, box_round(at, at + Vec3{1, 1, 1}));
    }
    int asked = 0;
    float first = 1;
    tree.on_way({-1, 0.5, 0.5}, {2000, 0, 0}, 0.1f, [&](std::uint32_t what) {
        ++asked;
        return first = std::min(first, (static_cast<float>(what) * 2 + 1) / 2000);
    });
    CHECK(first == 1.0f / 2000 && asked < 20);
}

void how_fast() {
    for (const std::uint32_t count : {100u, 1000u, 10000u, 100000u}) {
        Many many{.dice = {}, .tree = {}, .all = std::vector<One>(count)};
        const double wide = 4 * std::cbrt(static_cast<double>(count));
        for (std::uint32_t i = 0; i < count; ++i) {
            many.put(i, wide);
        }
        std::vector<Place> from;
        from.reserve(1000);
        for (int i = 0; i < 1000; ++i) {
            from.push_back({many.between(-wide, wide), many.between(-wide, wide), many.between(-wide, wide)});
        }
        std::size_t found = 0;
        double best = 1e9;  // of several rounds: whatever else the computer does only makes it slower
        for (int k = 0; k < 30; ++k) {
            const auto begun = std::chrono::steady_clock::now();
            for (const Place& at : from) {
                many.tree.on_way(at, {0.3f, -0.1f, 0.4f}, 0.3f, [&](std::uint32_t) { return ++found, 1.0f; });
            }
            best = std::min(best, std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - begun).count() / 1000);
        }
        std::printf("%6u boxes: %.0f ns for a short way, %.2f found, %d deep\n", count, best, static_cast<double>(found) / 30000, many.tree.deepest());
    }
}

}  // namespace

int main() {
    like_looking_at_all();
    stays_shallow();
    moves();
    shorter_ways();
    how_fast();
}
