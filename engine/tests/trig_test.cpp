// Our own sine, arc tangent and the like: as good as the library's, and the same to the last bit on every computer and with every compiler.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <print>
#include <utility>

#include "engine/base/trig.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr double kPi = std::numbers::pi, kLast = std::numeric_limits<double>::epsilon();

struct Worst {
    double error = 0;
    std::uint64_t all = 14695981039346656037U;
    void see(double ours, long double truth, double least = 0) {  // in units of the last digit
        error = std::max(error, static_cast<double>(std::abs(static_cast<long double>(ours) - truth)) / (kLast * std::max(static_cast<double>(std::abs(truth)), least)));
        all = (all ^ std::bit_cast<std::uint64_t>(ours)) * 1099511628211U;
    }
};

// Against the library with its longer numbers. Near a zero of the sine only the error in the angle itself counts, which is as large as its last digit.
void test_against_library() {
    Worst sine, cosine, tangent, arc, arc2, arc_cosine, power;
    for (int i = -200000; i <= 200000; ++i) {
        const double x = i * 1.00073e-4, wide = i * 0.913;
        const auto l = static_cast<long double>(x);
        sine.see(trig::sin(x), std::sin(l), 1e-3), cosine.see(trig::cos(x), std::cos(l), 1e-3);
        sine.see(trig::sin(wide), std::sin(static_cast<long double>(wide)), 1), cosine.see(trig::cos(wide), std::cos(static_cast<long double>(wide)), 1);
        arc.see(trig::atan(x), std::atan(l)), arc.see(trig::atan(wide), std::atan(static_cast<long double>(wide)));
        arc2.see(trig::atan2(x, 1.7), std::atan2(l, 1.7L)), arc2.see(trig::atan2(-1.7, x), std::atan2(-1.7L, l));
        arc2.see(trig::atan2(x, -1.7), std::atan2(l, -1.7L));
        power.see(trig::exp(x), std::exp(l)), power.see(trig::exp(x * 35), std::exp(static_cast<long double>(x * 35)));
        if (std::abs(x) < 1) {
            arc_cosine.see(trig::acos(x), std::acos(l)), tangent.see(trig::tan(x), std::tan(l));
        }
    }
    std::println("units of the last digit: sin {:.1f}, cos {:.1f}, tan {:.1f}, atan {:.1f}, atan2 {:.1f}, acos {:.1f}, exp {:.1f}", sine.error, cosine.error, tangent.error,
                 arc.error, arc2.error, arc_cosine.error, power.error);
    for (const Worst& w : {sine, cosine, tangent, arc, arc2, arc_cosine, power}) {
        CHECK(w.error < 4);
    }
    std::uint64_t all = 0;
    for (const Worst& w : {sine, cosine, tangent, arc, arc2, arc_cosine, power}) {
        all = all * 31 + w.all;
    }
    CHECK(all == 0x80e6104612b28a89U);  // whatever compiler and processor: a new number only where trig.hpp itself has changed
}

void test_ends() {
    CHECK(trig::sin(0.0) == 0 && trig::cos(0.0) == 1 && trig::exp(0.0) == 1 && trig::atan(0.0) == 0 && trig::acos(1.0) == 0 && trig::acos(-1.0) == kPi);
    CHECK(trig::atan2(0.0, 0.0) == 0 && trig::atan2(0.0, -1.0) == kPi && trig::atan2(-0.0, -1.0) == -kPi && trig::atan2(1.0, 0.0) == kPi / 2 && trig::atan2(-1.0, 0.0) == -kPi / 2);
    CHECK(std::signbit(trig::atan(-0.0)) && trig::atan(1e300) == kPi / 2 && trig::atan(-std::numeric_limits<double>::infinity()) == -kPi / 2);
    CHECK(trig::exp(1000.0) == std::numeric_limits<double>::infinity() && trig::exp(-1000.0) == 0 && trig::exp(-1000.0f) == 0);
    const double none = std::numeric_limits<double>::quiet_NaN();
    CHECK(std::isnan(trig::sin(none)) && std::isnan(trig::cos(std::numeric_limits<double>::infinity())) && std::isnan(trig::atan(none)) && std::isnan(trig::exp(none)));
    CHECK(trig::hypot(3.0f, 4.0f) == 5 && trig::hypot(3e30f, 4e30f) == 5e30f && trig::hypot(3.0, 4.0) == 5);
}

// What is not rounded to a float is the same as the library's in almost every case: the float next to it at worst.
void test_floats() {
    int other = 0;
    for (int i = -100000; i <= 100000; ++i) {
        const float x = static_cast<float>(i) * 7.3e-5f;
        for (const auto& [ours, its] : {std::pair{trig::sin(x), std::sin(x)}, {trig::cos(x), std::cos(x)}, {trig::atan(x), std::atan(x)}, {trig::exp(x), std::exp(x)}}) {
            CHECK(ours == its || std::nextafter(ours, its) == its);
            other += ours == its ? 0 : 1;
        }
    }
    std::println("of 800004 floats {} are the neighbour of the library's", other);
}

}  // namespace

int main() {
    test_ends();
    test_floats();
    test_against_library();
}
