// For tests that hold the physics against the real world: a published measurement or an exact solution, what comes out here with 60, 240 and 960 steps a
// second, and by how much it may be off. Each row is printed, so the table of errors is written by the tests themselves. What counts is 240 steps a second. The worlds are exact (Rules::exact).
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <print>
#include <string_view>

#include "engine/tests/check.hpp"

namespace measured {

inline constexpr std::array<int, 3> kRates{60, 240, 960};  // steps a second
inline constexpr std::size_t kCounts = 1;                  // of these the one that is checked

// `permitted`: in the unit of the value, not in percent. Returns whether it is right.
inline bool row(std::string_view what, double truth, const std::array<double, 3>& ours, double permitted) {
    std::println("{:<58} true {:>9.4f} | at 60: {:>9.4f} | at 240: {:>9.4f} | at 960: {:>9.4f} | may be off by {:.4f}, is off by {:.4f}{}", what, truth, ours[0], ours[1], ours[2], permitted, std::abs(ours[kCounts] - truth),
                 std::abs(ours[kCounts] - truth) <= permitted ? "" : "  <-- WRONG");
    return std::abs(ours[kCounts] - truth) <= permitted;
}

// What `of(steps a second)` gives at each rate. Under a sanitizer, where everything takes ten times as long, only the one that is checked.
template <typename Of>
std::array<double, 3> at_each_rate(const Of& of) {
    std::array<double, 3> all{};
    for (std::size_t i = 0; i < all.size(); ++i) {
        all[i] = !kWatched || i == kCounts ? static_cast<double>(of(kRates[i])) : std::nan("");
    }
    return all;
}

}  // namespace measured
