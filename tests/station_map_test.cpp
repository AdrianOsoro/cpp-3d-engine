// Ways through a station made by hand: from the street at one height over stairs to a platform at another, across the border
// of two regions, and never on to the tracks or through a wall.
#include <cmath>
#include <cstdlib>
#include <print>

#include "check.hpp"
#include "life/station_map.hpp"

namespace {

StationPlan::Floors empty(int x0, int z0, int width, int depth) {
    StationPlan::Floors f{"Made up", {}, x0, z0, width, depth, {}};
    f.feet.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(depth) * StationPlan::kLevels, StationPlan::kNone);
    return f;
}
void put(StationPlan::Floors& f, int x, int z, int halves, bool stair = false) {
    if (x < f.x0 || z < f.z0 || x >= f.x0 + f.width || z >= f.z0 + f.depth) {
        return;
    }
    auto* level = &f.feet[(static_cast<std::size_t>(z - f.z0) * static_cast<std::size_t>(f.width) + static_cast<std::size_t>(x - f.x0)) * StationPlan::kLevels];
    while (*level != StationPlan::kNone) {
        ++level;
    }
    *level = StationPlan::floor(halves, stair);
}

}  // namespace

int main() {
    // A platform at 4 (z 0 to 3) lies below a street at 8 (z 0 to 9, but not over the stairs); stairs at x 20 to 23, z 1.
    StationPlan::Floors west = empty(-30, 0, 30, 10), east = empty(0, 0, 40, 10);
    for (StationPlan::Floors* f : {&west, &east}) {
        for (int x = -30; x < 40; ++x) {
            for (int z = 0; z < 4; ++z) {
                if (x < 20 && !(x == 5 && z != 2)) {  // a wall with one gap at x 5
                    put(*f, x, z, 8);
                }
            }
            for (int z = 0; z < 10; ++z) {
                if (!(z < 4 && x < 24)) {
                    put(*f, x, z, 16);
                }
            }
        }
        for (int i = 0; i < 4; ++i) {
            put(*f, 20 + i, 1, 8 + 2 * i + 1, true);
        }
    }
    const StationMap map({west, east});
    const int street = map.cell_at({30.5, 8, 7.5}, 1), platform = map.cell_at({-20.5, 4, 1.5}, 1);
    CHECK(street >= 0 && platform >= 0);
    CHECK(map.cell_at({-20.5, 4, 1.5}, 1) != map.cell_at({-20.5, 8, 7.5}, 1));
    const auto ways = map.ways_to(platform);
    const auto path = map.path(ways, street);
    CHECK(path.has_value());
    CHECK(std::abs(path->points.front().y - 8) < 0.01 && std::abs(path->points.back().y - 4) < 0.01);
    bool gap = false;
    for (double s = 0; s < path->length(); s += 0.1) {
        const Spot p = path->at(s).at;
        const int x = static_cast<int>(std::floor(p.x));
        // A floor in this very column, half a block above or below at most: so much lies between two steps of a stair.
        // (cell_at counts heights twice, and would also take the column beside.)
        const Spot here{x + 0.5, p.y, std::floor(p.z) + 0.5};
        const int cell = map.cell_at(here, 1.05);
        CHECK(cell >= 0);
        CHECK(std::floor(map.place(cell).x) == std::floor(here.x) && std::floor(map.place(cell).z) == std::floor(here.z));
        if (x == 5) {
            gap = true;
            CHECK(p.z >= 2 && p.z <= 3);
        }
        if (x >= 20 && x < 24) {
            CHECK(p.z > 1 && p.z < 2);  // only over the stairs
        }
    }
    CHECK(gap);
    CHECK(path->length() < 80);
    // Without the stairs nobody comes down: a whole block is no step.
    StationPlan::Floors broken = empty(0, 0, 40, 10);
    for (int x = 0; x < 40; ++x) {
        put(broken, x, 1, x < 20 ? 8 : 10);
    }
    const StationMap other({broken});
    CHECK(!other.path(other.ways_to(other.cell_at({2.5, 4, 1.5}, 1)), other.cell_at({30.5, 5, 1.5}, 1)));
    std::println("station_map_test passed: {:.1f} blocks over the stairs", path->length());
}
