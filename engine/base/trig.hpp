// Sine, arc tangent and the like of our own. Each maths library rounds its last digits in its own way, and some even by what the processor can do, so the
// same crates would fall differently on another computer. These here only add, multiply, divide and take roots, which every processor rounds alike.
//
// All reckon in doubles, within a few units of their last digit, so what is rounded to a float is as good as a float can be. Angles are in radians; beyond
// a million turns they grow less exact. For what moves bodies; pictures and sounds may take the library's.
#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>

namespace engine::trig {

// Terms of a series: by[0] + by[1] x + by[2] x^2 ..., from the smallest on.
template <std::size_t N>
constexpr double series(const std::array<double, N>& by, double x) {
    double sum = 0;
    for (std::size_t i = N; i-- > 0;) {
        sum = sum * x + by[i];
    }
    return sum;
}
// 1/first!, then each divided by the next `step` numbers and by `sign`.
template <std::size_t N>
constexpr std::array<double, N> factorials(int first, int step, double sign) {
    std::array<double, N> by{};
    double now = 1;
    for (int k = 2; k <= first; ++k) {
        now /= k;
    }
    for (std::size_t i = 0; i < N; ++i) {
        by[i] = now;
        for (int k = 1; k <= step; ++k) {
            now /= first + static_cast<int>(i) * step + k;
        }
        now *= sign;
    }
    return by;
}

struct SinCos {
    double sin, cos;
};
inline SinCos sin_cos(double x) {
    if (!(std::abs(x) < 1e15)) {  // no angle any more, or none at all
        return {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    }
    // Less whole quarters. A quarter in three parts: the first two end in zeros, so that taking them away rounds nothing.
    constexpr double kQuarter1 = 0x1.921fb544p+0, kQuarter2 = 0x1.0b4611a6p-34, kQuarter3 = 0x1.3198a2e037073p-69;
    constexpr auto kSine = factorials<9>(1, 2, -1);
    constexpr auto kCosine = factorials<10>(0, 2, -1);
    const double quarters = std::floor(x * (2 / std::numbers::pi) + 0.5), rest = ((x - quarters * kQuarter1) - quarters * kQuarter2) - quarters * kQuarter3;
    const double s = rest * series(kSine, rest * rest), c = series(kCosine, rest * rest);
    switch (static_cast<std::int64_t>(quarters) & 3) {
        case 0: return {s, c};
        case 1: return {c, -s};
        case 2: return {-s, -c};
        default: return {-c, s};
    }
}
inline double sin(double x) { return sin_cos(x).sin; }
inline double cos(double x) { return sin_cos(x).cos; }
inline double tan(double x) {
    const SinCos both = sin_cos(x);
    return both.sin / both.cos;
}

inline double atan(double x) {
    constexpr auto kParts = [] {  // 1, -1/3, 1/5 ...
        std::array<double, 14> by{};
        for (std::size_t i = 0; i < by.size(); ++i) {
            by[i] = (i % 2 == 0 ? 1.0 : -1.0) / static_cast<double>(2 * i + 1);
        }
        return by;
    }();
    const double high = std::abs(x);
    double t = high > 1 ? 1 / high : high;
    // Half the angle, twice: then it is at most an eighth of a right angle, and few terms are enough.
    t = t / (1 + std::sqrt(1 + t * t));
    t = t / (1 + std::sqrt(1 + t * t));
    const double angle = 4 * t * series(kParts, t * t);
    return std::copysign(high > 1 ? std::numbers::pi / 2 - angle : angle, x);
}
// Of the way (x, y): from -pi to pi, and 0 where there is none.
inline double atan2(double y, double x) {
    if (x == 0 && y == 0) {
        return std::copysign(std::signbit(x) ? std::numbers::pi : 0.0, y);
    }
    if (std::abs(y) > std::abs(x)) {
        return std::copysign(std::numbers::pi / 2, y) - atan(x / y);
    }
    return x > 0 ? atan(y / x) : std::copysign(std::numbers::pi, y) + atan(y / x);
}
inline double acos(double x) { return atan2(std::sqrt((1 - x) * (1 + x)), x); }

inline double exp(double x) {
    if (!(x < 709)) {
        return x >= 709 ? std::numeric_limits<double>::infinity() : x;
    }
    if (x < -708) {
        return 0;
    }
    constexpr double kLog1 = 0x1.62e42ffp-1, kLog2 = -0x1.718432a1b0e26p-35;  // of 2, the first with zeros at its end
    constexpr auto kParts = factorials<15>(0, 1, 1);
    const double doubled = std::floor(x / std::numbers::ln2 + 0.5), rest = (x - doubled * kLog1) - doubled * kLog2;
    return series(kParts, rest) * std::bit_cast<double>((static_cast<std::uint64_t>(static_cast<std::int64_t>(doubled) + 1023)) << 52);
}

// The same for floats.
inline float sin(float x) { return static_cast<float>(sin(static_cast<double>(x))); }
inline float cos(float x) { return static_cast<float>(cos(static_cast<double>(x))); }
inline float tan(float x) { return static_cast<float>(tan(static_cast<double>(x))); }
inline float atan(float x) { return static_cast<float>(atan(static_cast<double>(x))); }
inline float atan2(float y, float x) { return static_cast<float>(atan2(static_cast<double>(y), static_cast<double>(x))); }
inline float acos(float x) { return static_cast<float>(acos(static_cast<double>(x))); }
inline float exp(float x) { return static_cast<float>(exp(static_cast<double>(x))); }

// How long a way is that goes x and y. In doubles, so that no square of a float is too large or too small.
inline float hypot(float x, float y) { return static_cast<float>(std::sqrt(static_cast<double>(x) * static_cast<double>(x) + static_cast<double>(y) * static_cast<double>(y))); }
inline double hypot(double x, double y) { return std::sqrt(x * x + y * y); }

}  // namespace engine::trig
