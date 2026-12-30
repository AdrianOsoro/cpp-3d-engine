// The slopes of the waves: they fit together at the edges, water stays level, and the smaller pictures keep what they lose as roughness.
// And the waves stay where they are when the eye moves, and run with the wind.
#include <algorithm>
#include <cmath>
#include <print>

#include "engine/tests/check.hpp"
#include "engine/view/water.hpp"

using namespace engine;

namespace {

void test_map() {
    const WaveMap waves = make_waves();
    CHECK(waves.levels.size() == 9 && waves.levels.front().size() == WaveMap::kEdge * WaveMap::kEdge && waves.levels.back().size() == 1);
    CHECK(make_waves().levels == waves.levels);
    const auto& finest = waves.levels.front();
    const auto step = [&](std::size_t from, std::size_t to) { return std::hypot(finest[from][0] - finest[to][0], finest[from][1] - finest[to][1]); };
    double inside = 0, over_edge = 0, first = 0, second = 0;
    for (std::size_t z = 0; z < WaveMap::kEdge; ++z) {
        const std::size_t row = z * WaveMap::kEdge;
        over_edge += step(row + WaveMap::kEdge - 1, row) / WaveMap::kEdge;
        for (std::size_t x = 0; x + 1 < WaveMap::kEdge; ++x) {
            inside += step(row + x, row + x + 1) / (WaveMap::kEdge * (WaveMap::kEdge - 1));
        }
        for (std::size_t x = 0; x < WaveMap::kEdge; ++x) {
            first += finest[row + x][0];
            second += finest[row + x][1];
        }
    }
    CHECK(over_edge < 1.5 * inside);  // no seam where one square ends and the next begins
    CHECK(std::hypot(first, second) / static_cast<double>(finest.size()) < 1);
    const double all = waves.levels.back()[0][2];
    for (const auto& level : waves.levels) {
        double square = 0;
        for (const WaveMap::Point& one : level) {
            square += one[2];
        }
        CHECK(std::abs(square / static_cast<double>(level.size()) - all) < 1);  // of 127
    }
    CHECK(std::abs(std::sqrt(all / 127) - WaveMap::kSteep) < 0.01);
}

// Where a place in the world lies in the square of one size of waves, as the shader works it out from the eye.
struct InSquare {
    double first, second;
};
InSquare found(const WavePlace& at, std::size_t size, Place eye, Place where) {
    const double east = where.x - eye.x, south = where.z - eye.z, edge = kWaveEdges[size];
    const double first = at.first + (east * at.east + south * at.south) / edge, second = at.second + (south * at.east - east * at.south) / edge;
    return {first - std::floor(first), second - std::floor(second)};
}
double apart(InSquare a, InSquare b) {  // in parts of the square, over whose edges one comes in again on the other side
    const auto way = [](double by) { return std::abs(by - std::round(by)); };
    return std::hypot(way(a.first - b.first), way(a.second - b.second));
}

void test_places() {
    for (const Water water : {Water{.wind_east = 3, .wind_south = -1}, Water{.wind_east = -0.4F, .wind_south = 0}, Water{.wind_east = 0, .wind_south = 0}}) {
        const double wind = std::hypot(water.wind_east, water.wind_south);
        // Near the middle of the world and as far from it as a game may go, at the start and after a hundred days.
        for (const double far : {0.0, 30'000'000.0}) {
            for (const double seconds : {0.0, 8'640'000.0}) {
                const Place where{far + 3, 0, 5 - far}, eye{far, 9, -far}, moved{far + 7.3, 2, 11.9 - far};
                const auto now = places_of_waves(water, eye, seconds), from_there = places_of_waves(water, moved, seconds), later = places_of_waves(water, eye, seconds + 0.1);
                double runs_east = 0, runs_south = 0;
                for (std::size_t i = 0; i < kWaveSizes; ++i) {
                    const InSquare here = found(now[i], i, eye, where);
                    CHECK(apart(here, found(from_there[i], i, moved, where)) < 1e-5);
                    // What is here now, where is it a tenth of a second later?
                    const double edge = kWaveEdges[i], way = apart(here, found(later[i], i, eye, where)) * edge;
                    CHECK(way <= 0.1 * wind + 1e-3 && (wind == 0) == (way < 1e-3));
                    const double first = now[i].first - later[i].first, second = now[i].second - later[i].second;
                    const double along = (first - std::round(first)) * edge, across = (second - std::round(second)) * edge;
                    runs_east += along * now[i].east - across * now[i].south;
                    runs_south += along * now[i].south + across * now[i].east;
                }
                CHECK(wind == 0 || runs_east * water.wind_east + runs_south * water.wind_south > 0.8 * wind * std::hypot(runs_east, runs_south));
            }
        }
    }
}

}  // namespace

int main() {
    test_map();
    test_places();
    std::println("waves: all as they should be");
}
