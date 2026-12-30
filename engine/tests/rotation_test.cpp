// Turns against a slow simple way (rotation by the formula, in doubles), against each other, and over a million steps.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>
#include <random>

#include "engine/base/rotation.hpp"
#include "engine/tests/check.hpp"
#include "engine/things/motion.hpp"

using namespace engine;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

float apart(Vec3 a, Vec3 b) { return std::sqrt(dot(a - b, a - b)); }
bool near(Vec3 a, Vec3 b, float most = 2e-6f) { return apart(a, b) <= most; }
// The angle between two turns: 0 also for q and -q.
double angle(Quat a, Quat b) {
    const Quat d = back(a) * b;
    return 2 * std::atan2(std::sqrt(static_cast<double>(d.x * d.x + d.y * d.y + d.z * d.z)), std::abs(static_cast<double>(d.w)));
}

struct Random {
    std::mt19937 dice{7};  // its numbers are the same everywhere; the standard's distributions are not
    float number(float low, float high) { return low + (high - low) * static_cast<float>(dice() >> 8) / 16777216.0f; }
    Vec3 axis() {
        while (true) {
            const Vec3 v{number(-1, 1), number(-1, 1), number(-1, 1)};
            if (const float d = dot(v, v); d > 0.01f && d < 1) {
                return unit(v);
            }
        }
    }
    Quat turn() { return turn_about(axis(), number(-kPi, kPi)); }
    Vec3 point(float size = 1) { return {number(-size, size), number(-size, size), number(-size, size)}; }
};

// Rodrigues' formula, in doubles.
Vec3 slowly(Vec3 axis, double radians, Vec3 v) {
    const double x = axis.x, y = axis.y, z = axis.z, c = std::cos(radians), s = std::sin(radians), d = (x * v.x + y * v.y + z * v.z) * (1 - c);
    return {static_cast<float>(v.x * c + (y * v.z - z * v.y) * s + x * d), static_cast<float>(v.y * c + (z * v.x - x * v.z) * s + y * d),
            static_cast<float>(v.z * c + (x * v.y - y * v.x) * s + z * d)};
}

void test_turning() {
    // By hand: the right hand's way.
    CHECK(near(turned(turn_about({0, 1, 0}, kPi / 2), {0, 0, -1}), {-1, 0, 0}) && near(turned(turn_about({1, 0, 0}, kPi / 2), {0, 0, -1}), {0, 1, 0}));
    CHECK(near(turned(turn_about({0, 0, 1}, kPi / 2), {1, 0, 0}), {0, 1, 0}) && turned(Quat{}, {1, 2, 3}).y == 2);
    Random r;
    for (int i = 0; i < 20000; ++i) {
        const Vec3 axis = r.axis(), v = r.point();
        const float radians = r.number(-2 * kPi, 2 * kPi);
        const Quat q = turn_about(axis, radians), p = r.turn();
        CHECK(near(turned(q, v), slowly(axis, static_cast<double>(radians), v)));
        CHECK(near(turned(p * q, v), turned(p, turned(q, v))) && near(turned(back(q), turned(q, v)), v));  // first q, then p
        CHECK(near(matrix(q) * v, turned(q, v)) && near((matrix(p) * matrix(q)) * v, turned(p * q, v), 3e-6f));
    }
}

void test_looks_as_a_pose() {
    for (float turn = -4; turn < 4; turn += 0.37f) {
        for (float tilt = -1.5f; tilt < 1.5f; tilt += 0.21f) {
            CHECK(near(turned(looking(turn, tilt), {0, 0, -1}), Vec3{std::sin(turn) * std::cos(tilt), std::sin(tilt), -std::cos(turn) * std::cos(tilt)}));
            CHECK(std::abs(turned(looking(turn, tilt), {1, 0, 0}).y) < 1e-6f);  // the right hand stays level
        }
    }
}

void test_matrices() {
    Random r;
    for (int i = 0; i < 5000; ++i) {
        const Quat q = r.turn();
        const Mat3 m = matrix(q) * scaling({r.number(0.5f, 3), r.number(0.5f, 3), r.number(0.5f, 3)}) * matrix(r.turn());
        const Vec3 v = r.point();
        CHECK(near(inverse(m) * (m * v), v, 1e-5f) && near(m * (inverse(m) * v), v, 1e-5f));
        CHECK(near(flipped(matrix(q)) * v, turned(back(q), v)) && std::abs(determinant(matrix(q)) - 1) < 2e-6f);
    }
}

void test_transforms() {
    Random r;
    for (int i = 0; i < 5000; ++i) {
        const Local a{r.point(5), r.turn()}, b{r.point(5), r.turn()};
        const Vec3 v = r.point();
        CHECK(near((a * b).put(v), a.put(b.put(v)), 1e-5f) && near(inverse(a).put(a.put(v)), v, 1e-5f) && near((a * inverse(a)).put(v), v, 1e-5f));
        CHECK(near(placement(a).put(v), a.put(v), 1e-5f));
        // 300 km from the middle: a child is found again where it was put, to a hundredth of a millimetre.
        const Transform parent{{300000.25 + i, 40, -299999.5}, r.turn()};
        const Transform child = parent * b;
        const Local again = seen_from(parent, child);
        CHECK(near(again.at, b.at, 1e-5f) && angle(again.turn, b.turn) < 2e-6);
        CHECK(near(child.put(v) - parent.at, turned(parent.turn, b.put(v)), 1e-5f));
        CHECK(near(placement(child, parent.at).put(v), child.put(v) - parent.at, 1e-5f));
    }
}

void test_between() {
    Random r;
    for (int i = 0; i < 5000; ++i) {
        const Quat a = r.turn(), b = r.turn();
        const double whole = angle(a, b);
        CHECK(whole <= std::numbers::pi + 1e-6);
        for (const float part : {0.0f, 0.1f, 0.5f, 0.75f, 1.0f}) {
            const Quat m = between(a, b, part), other = between(a, {-b.x, -b.y, -b.z, -b.w}, part);
            // An even speed, and never the long way round. Two turns just half a round apart have two ways that are equally short.
            CHECK(std::abs(angle(a, m) - whole * static_cast<double>(part)) < 1e-3 && std::abs(dot(m, m) - 1) < 1e-6f);
            CHECK(whole > 3.14 || angle(m, other) < 2e-3);
        }
        const Quat close = a * turn_about(r.axis(), 0.01f);  // where the straight line is taken
        CHECK(std::abs(angle(a, between(a, close, 0.25f)) - 0.0025) < 1e-5);
    }
    // From 170 degrees to 190 it is 20 degrees through the back, not 340 through the front.
    const Quat m = between(looking(kPi * 17 / 18, 0), looking(kPi * 19 / 18, 0), 0.5f);
    CHECK(near(turned(m, {0, 0, -1}), {0, 0, 1}, 1e-5f));
}

void test_a_million_steps() {
    const Vec3 axis = unit(Vec3{1, 2, -3});
    const float each = 0.05f;  // three radians a second
    const Quat step = turn_about(axis, each);
    Quat q;
    double longest = 0;
    for (int i = 0; i < 1000000; ++i) {
        q = evened(step * q);
        longest = std::max(longest, std::abs(static_cast<double>(dot(q, q)) - 1));
    }
    // What the step really turns by, as it stands in its floats: only the joining is judged here, not the rounding of 0.05.
    const double really = 2 * std::atan2(std::sqrt(static_cast<double>(step.x) * step.x + static_cast<double>(step.y) * step.y + static_cast<double>(step.z) * step.z), static_cast<double>(step.w));
    const double all = std::remainder(really * 1e6, 4 * std::numbers::pi);
    const double off = angle(q, {static_cast<float>(axis.x * std::sin(all / 2)), static_cast<float>(axis.y * std::sin(all / 2)), static_cast<float>(axis.z * std::sin(all / 2)), static_cast<float>(std::cos(all / 2))});
    const Vec3 still = turned(q, axis);
    std::println("a million steps: length off by {:.1e}, turned {:.5f} radians too far or too little of {:.0f}, axis moved {:.1e}", longest, off, really * 1e6, static_cast<double>(apart(still, axis)));
    CHECK(longest < 1e-6 && off < 0.001 && apart(still, axis) < 1e-3f);
}

}  // namespace

int main() {
    test_turning();
    test_looks_as_a_pose();
    test_matrices();
    test_transforms();
    test_between();
    test_a_million_steps();
    std::println("rotation: all good");
}
