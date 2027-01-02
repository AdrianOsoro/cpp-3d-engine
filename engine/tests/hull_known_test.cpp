// Two hulls that are asked about step after step, with what was found the step before and without: both have to say the same. And what hovers between two ways
// out stays with one. With the word "bench" it says what that saves.
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <print>
#include <string_view>
#include <vector>

#include "engine/rigid/shapes/hull.hpp"
#include "engine/rigid/shapes/hull_known.hpp"
#include "engine/rigid/shapes/touch.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kFaceIsBetter = 0.004f, kStay = 0.001f;  // metres, as touch() has them
constexpr float kReach = 0.02f;

struct Chance {
    Dice dice;
    float some(float low, float high) { return low + (high - low) * (static_cast<float>(dice.next(1'000'001)) / 1'000'000); }
    Vec3 on_ball() {
        for (;;) {
            if (const Vec3 v{some(-1, 1), some(-1, 1), some(-1, 1)}; dot(v, v) < 1 && dot(v, v) > 0.01f) {
                return unit(v);
            }
        }
    }
    Quat turn() { return evened(Quat{some(-1, 1), some(-1, 1), some(-1, 1), some(-1, 1) + 0.01f}); }
};
Hull stone(Chance& chance, int most) {
    const Vec3 size{chance.some(0.3f, 1), chance.some(0.3f, 1), chance.some(0.3f, 1)};
    std::vector<Vec3> p;
    for (int i = 0; i < 4 * most; ++i) {
        const Vec3 v = chance.on_ball();
        p.push_back({v.x * size.x, v.y * size.y, v.z * size.z});
    }
    return Hull(p, most);
}
Hull crate(Vec3 half) {
    std::vector<Vec3> p;
    for (int i = 0; i < 8; ++i) {
        p.push_back({i % 2 == 0 ? -half.x : half.x, i / 2 % 2 == 0 ? -half.y : half.y, i / 4 == 0 ? -half.z : half.z});
    }
    return Hull(p);
}

// In double.
double gap_along(const Solid& a, Quat turn_a, const Solid& b, Quat turn_b, Vec3 offset, Vec3 way) {
    const auto ends = [](const Solid& s, Quat turn, Vec3 n) {
        const Vec3 own = turned(back(turn), n);
        if (s.shape == Shape::box) {
            return static_cast<double>(std::abs(own.x) * s.half.x + std::abs(own.y) * s.half.y + std::abs(own.z) * s.half.z);
        }
        double most = -1e30;
        for (int i = 0; i < s.hull->corners(); ++i) {
            most = std::max(most, static_cast<double>(dot(own, s.hull->corner(i))));
        }
        return most;
    };
    return static_cast<double>(dot(offset, way)) - ends(a, turn_a, way) - ends(b, turn_b, Vec3{} - way);
}
float least_gap(const Touch& t) {
    float least = std::numeric_limits<float>::infinity();
    for (int i = 0; i < t.count; ++i) {
        least = std::min(least, t.point[static_cast<std::size_t>(i)].gap);
    }
    return least;
}

struct Walk {  // two that touch or nearly, and how fast they move
    Solid a, b;
    Quat turn_a, turn_b;
    Vec3 offset, way, axis;
    void step() {
        offset = offset + way;
        turn_b = evened(turn_about(axis, length(way)) * turn_b);
    }
};
Walk walk(Chance& chance, const Solid& a, const Solid& b, float speed) {
    Walk w{.a = a, .b = b, .turn_a = chance.turn(), .turn_b = chance.turn(), .offset = {}, .way = chance.on_ball() * speed, .axis = chance.on_ball()};
    const Vec3 to = chance.on_ball();
    float low = 0, high = 4;
    for (int i = 0; i < 20; ++i) {
        const float far = (low + high) / 2;
        (least_gap(touch(a, w.turn_a, b, w.turn_b, to * far, 0)) < 0 ? low : high) = far;
    }
    w.offset = to * (low + chance.some(-0.03f, 0.04f));
    return w;
}

constexpr std::uint64_t kSame = 0xde7721669dd58414;  // on every computer and in every build

void test_says_the_same() {
    Chance chance;
    std::uint64_t all = 0xcbf29ce484222325;
    const auto mix = [&](float v) { all = (all ^ std::bit_cast<std::uint32_t>(v)) * 0x100000001b3; };
    constexpr std::array<float, 6> kSpeeds{0, 1e-6f, 1e-5f, 1e-4f, 1e-3f, 1e-2f};
    std::array<int, 6> asked{}, short_way{};
    double worse = 0, other = 0;
    int parted = 0, edges = 0, late = 0;
    for (int i = 0; i < (kWatched ? 120 : 3000); ++i) {
        const auto k = static_cast<std::size_t>(i) % kSpeeds.size();
        const Hull one = stone(chance, 8 + static_cast<int>(chance.dice.next(25))), two = stone(chance, 8 + static_cast<int>(chance.dice.next(25)));
        const Solid box{.half = {chance.some(0.2f, 1), chance.some(0.2f, 1), chance.some(0.2f, 1)}};
        Walk w = walk(chance, i % 4 == 3 ? box : solid_of(one), solid_of(two), kSpeeds[k]);
        LastSearch known;
        for (int n = 0; n < 40; ++n, w.step()) {
            const LastSearch before = known;
            const Touch with = touch(w.a, w.turn_a, w.b, w.turn_b, w.offset, kReach, {}, &known), without = touch(w.a, w.turn_a, w.b, w.turn_b, w.offset, kReach);
            const bool is_short = before.says != LastSearch::Says::nothing && before.turn == known.turn && before.offset == known.offset;
            ++asked[k], short_way[k] += is_short && kSpeeds[k] > 0 ? 1 : 0;
            mix(with.away.x), mix(with.away.y), mix(with.away.z), mix(least_gap(with));
            if (is_short && known.says == LastSearch::Says::parts && kSpeeds[k] > 0) {
                ++parted;
                CHECK(with.count == 0 && without.count == 0);  // not nearly: a direction that parts them parts them
            }
            if (with.count == 0 || without.count == 0) {
                // One has found a direction with a little more room than the other, and that lies beyond the reach. Or two lie beside each other, and the face that
                // wins without has nothing over it, but that from before has: then they are apart, or the deepest corner would have been named.
                const bool same = with.count == without.count;
                late += same ? 0 : 1;
                CHECK(same || std::min(least_gap(with), least_gap(without)) > (without.count == 0 ? 0 : kReach) - kFaceIsBetter - kStay - 1e-5f);
                continue;
            }
            edges += (with.point[0].name >> 31) != 0 ? 1 : 0;
            const double is = gap_along(w.a, w.turn_a, w.b, w.turn_b, w.offset, with.away), should = gap_along(w.a, w.turn_a, w.b, w.turn_b, w.offset, without.away);
            worse = std::max(worse, should - is), other = std::max(other, is - should);
            CHECK(std::abs(should - is) < static_cast<double>(kFaceIsBetter + kStay) + 1e-5);
            if (n == 0 || kSpeeds[k] == 0) {
                CHECK(with.away == without.away && with.count == without.count && with.point[0].name == without.point[0].name);
            }
        }
    }
    for (std::size_t k = 1; k < kSpeeds.size(); ++k) {
        std::println("at {:.3g} mm a step {:.0f} % are answered by what was known", 1000 * static_cast<double>(kSpeeds[k]), 100.0 * short_way[k] / asked[k]);
    }
    std::println("the way out is at most {:.2g} m longer and {:.2g} m shorter than without; {} were parted by what parted them before, {} by edges, {} at the end of the reach; 0x{:x}", worse, other, parted, edges, late, all);
    CHECK(parted > 100 && edges > 100 && short_way[1] > asked[1] * 9 / 10 && short_way[3] > asked[3] / 2);
    CHECK(kWatched || all == kSame);
}

// On one side of a crate there is 1 mm more room than on the next, and that is the margin by which another way out must be better. It trembles by half a millimetre: without
// what was known it is now on the one, now on the other.
void test_hovers() {
    Chance chance;
    const Hull one = crate({0.5f, 0.5f, 0.5f}), two = crate({0.5f, 0.5f, 0.5f});
    const Quat a = back(one.lies().turn), b = back(two.lies().turn);
    const auto number = [&](Vec3 way) {
        int best = 0;
        for (int f = 1; f < one.faces(); ++f) {
            best = dot(turned(a, one.out(f)), way) > dot(turned(a, one.out(best)), way) ? f : best;
        }
        return best;
    };
    const bool up_is_first = number({0, 1, 0}) < number({1, 0, 0});
    for (const bool remembers : {false, true}) {
        LastSearch known;
        Touch last;
        int changes = 0, fewer = 0;
        for (int i = 0; i < 1000; ++i) {
            const float less = 0.98f + chance.some(-0.00025f, 0.00025f), more = 0.981f + chance.some(-0.00025f, 0.00025f);
            const Vec3 offset = up_is_first ? Vec3{more, less, 0} : Vec3{less, more, 0};  // of two that are as good the face with the lower number wins
            const Touch t = touch(solid_of(one), a, solid_of(two), b * turn_about(chance.on_ball(), chance.some(0, 0.0001f)), offset, kReach, {}, remembers ? &known : nullptr);
            changes += i > 0 && dot(t.away, last.away) < 0.9f ? 1 : 0, fewer += t.count != 4 ? 1 : 0;
            last = t;
        }
        std::println("a crate that trembles at the edge of another, {} what was known: it is pushed another way {} times in 1000 steps, {} times not at four points", remembers ? "with" : "without", changes, fewer);
        CHECK(remembers ? changes <= 1 && fewer == 0 : changes > 10);
    }
}

void bench() {
    for (const int corners : {8, 16, 32, 64}) {
        Chance chance;
        std::vector<Hull> hulls;
        std::vector<Walk> walks;
        constexpr int kPairs = 400, kTimes = 100;
        hulls.reserve(2 * kPairs);
        for (int i = 0; i < kPairs; ++i) {
            hulls.push_back(stone(chance, corners)), hulls.push_back(stone(chance, corners));
            walks.push_back(walk(chance, solid_of(hulls[hulls.size() - 2]), solid_of(hulls.back()), 1e-5f));
        }
        std::array<double, 2> took{};
        for (const bool remembers : {false, true}) {
            std::vector<LastSearch> known(walks.size());
            const auto began = std::chrono::steady_clock::now();
            int found = 0;
            for (int n = 0; n < kTimes; ++n) {
                for (std::size_t i = 0; i < walks.size(); ++i) {
                    const Walk& w = walks[i];
                    found += touch(w.a, w.turn_a, w.b, w.turn_b, w.offset + w.way * static_cast<float>(n), kReach, {}, remembers ? &known[i] : nullptr).count;
                }
            }
            CHECK(found > 0);
            took[remembers ? 1 : 0] = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count() / kTimes / kPairs;
        }
        std::println("{} corners: {:.2f} us a pair, with what was known {:.2f}", corners, took[0], took[1]);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "bench") {
        bench();
        return 0;
    }
    test_says_the_same();
    test_hovers();
}
