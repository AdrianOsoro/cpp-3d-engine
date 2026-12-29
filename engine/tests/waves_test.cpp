// The slopes of the waves: they fit together at the edges, water stays level, and the smaller pictures keep what they lose as roughness.
#include "engine/view/waves.hpp"

#include <cmath>
#include <print>

#include "engine/tests/check.hpp"

using namespace engine;

int main() {
    const Waves waves = make_waves();
    CHECK(waves.levels.size() == 9 && waves.levels.front().size() == Waves::kEdge * Waves::kEdge && waves.levels.back().size() == 1);
    CHECK(make_waves().levels == waves.levels);
    const auto& finest = waves.levels.front();
    const auto step = [&](std::size_t from, std::size_t to) { return std::hypot(finest[from][0] - finest[to][0], finest[from][1] - finest[to][1]); };
    double inside = 0, over_edge = 0, east = 0, south = 0;
    for (std::size_t z = 0; z < Waves::kEdge; ++z) {
        const std::size_t row = z * Waves::kEdge;
        over_edge += step(row + Waves::kEdge - 1, row) / Waves::kEdge;
        for (std::size_t x = 0; x + 1 < Waves::kEdge; ++x) {
            inside += step(row + x, row + x + 1) / (Waves::kEdge * (Waves::kEdge - 1));
        }
        for (std::size_t x = 0; x < Waves::kEdge; ++x) {
            east += finest[row + x][0];
            south += finest[row + x][1];
        }
    }
    CHECK(over_edge < 1.5 * inside);  // no seam where one square ends and the next begins
    CHECK(std::hypot(east, south) / static_cast<double>(finest.size()) < 1);
    const double all = waves.levels.back()[0][2];
    for (const auto& level : waves.levels) {
        double square = 0;
        for (const Waves::Point& one : level) {
            square += one[2];
        }
        CHECK(std::abs(square / static_cast<double>(level.size()) - all) < 1);  // of 127
    }
    CHECK(all > 3);
    std::println("waves: all as they should be");
}
