// The relief of a surface: which way it leans, that it goes on over its edges, and that the smaller ones forget no unevenness.
#include "engine/view/relief.hpp"

#include <cmath>
#include <numbers>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

int at(const Relief& r, int x, int y, int which) { return r.points[static_cast<std::size_t>(4 * (y * r.width + x) + which)]; }

// Waves that run to the right, 64 points in one metre: the slope is what the formula says, and nothing leans down.
void test_slopes() {
    constexpr int kEdge = 64;
    constexpr float kTurn = 2 * std::numbers::pi_v<float>;
    std::vector<float> heights, rough;
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            heights.push_back(0.1F * std::sin(kTurn * static_cast<float>(x) / kEdge));
            rough.push_back(y < kEdge / 2 ? 0.2F : 1);
        }
    }
    const Relief r = make_relief(kEdge, kEdge, heights, rough, 1);
    for (int x = 0; x < kEdge; ++x) {
        const float slope = 0.1F * kTurn * std::cos(kTurn * static_cast<float>(x) / kEdge);
        CHECK(std::abs(static_cast<float>(at(r, x, 5, 0) - 128) / 127 - slope) < 0.006F && at(r, x, 5, 1) == 128 && at(r, x, 5, 2) == 0);  // also at the edges
    }
    CHECK(at(r, 0, 0, 3) == 51 && at(r, 0, 40, 3) == 255);
    // Down to one point: it is level, and as uneven as the waves were. The mean of the squares of a cosine is a half.
    const std::vector<Relief> all = with_smaller_ones(r);
    CHECK(all.size() == 7 && all.back().width == 1 && at(all.back(), 0, 0, 0) == 128 && at(all.back(), 0, 0, 1) == 128);
    const float uneven = static_cast<float>(at(all.back(), 0, 0, 2)) / 255, formula = 0.1F * kTurn / std::numbers::sqrt2_v<float>;
    std::println("waves of 0.63 at most look from afar as if level and uneven by {:.3f}, the formula says {:.3f}", uneven, formula);
    CHECK(std::abs(uneven - formula) < 0.01F && at(all.back(), 0, 0, 3) == 153);
    // What leans one way does so from afar too, and is not uneven.
    const std::vector<Relief> leans = with_smaller_ones(Relief{2, 2, {192, 64, 0, 255, 192, 64, 0, 255, 192, 64, 0, 255, 192, 64, 0, 255}});
    CHECK(at(leans.back(), 0, 0, 0) == 192 && at(leans.back(), 0, 0, 1) == 64 && at(leans.back(), 0, 0, 2) == 0);
}

void test_refused() {
    const std::vector<float> four(4, 0.0F), three(3, 0.0F);
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(make_relief(2, 2, three, {}, 1)); }));
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(make_relief(2, 2, four, three, 1)); }));
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(make_relief(0, 2, {}, {}, 1)); }));
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(make_relief(2, 2, four, {}, 0)); }));
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(with_smaller_ones(Relief{2, 2, {1, 2, 3}})); }));
}

}  // namespace

int main() {
    test_slopes();
    test_refused();
    std::println("reliefs: all good");
}
