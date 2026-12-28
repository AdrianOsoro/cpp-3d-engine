#include <algorithm>
#include <format>

#include "words/australia.hpp"
#include "words/labels.hpp"
#include "words/signs.hpp"
#include "words/stories.hpp"

namespace {

// White on blue, on two opposite corners.
void corner(World& world, int y, const StreetCorner& c) {
    for (const int side : {-1, 1}) {
        for (const auto& [in_x, in_z] : {std::pair{0, 0}, {1, 0}, {0, 1}, {1, 1}, {2, 0}, {0, 2}, {-1, 0}, {0, -1}}) {
            if (street_sign(world, c.x + side * (c.half_x - in_x), y + 1, c.z - side * (c.half_z - in_z), c.north_south, c.east_west)) {
                break;
            }
        }
    }
}

// On the white block of each pole of the stop, readable from all sides that are free.
void tram_stop(World& world, int y, const TramStopSign& stop) {
    constexpr int kNear = 14, kTall = 8;
    const BlockId lime = world.id("lime_concrete"), white = world.id("white_concrete");
    Lines lines = wrapped(stop.name);
    lines.resize(std::min<std::size_t>(lines.size(), 2));
    lines.insert(lines.begin(), "Tram stop");
    lines.push_back(std::format("Route {}", stop.route));
    for (int z = stop.z - kNear; z <= stop.z + kNear; ++z) {
        for (int x = stop.x - kNear; x <= stop.x + kNear; ++x) {
            for (int h = y + 2; h <= y + kTall; ++h) {
                if (!world.inside(x, h, z) || world.get(x, h, z) != lime || world.get(x, h - 1, z) != white) {
                    continue;
                }
                for (const Dir d : all_dirs) {
                    hang_sign(world, x + dx(d), h - 1, z + dz(d), d, lines, {"warped", Dye::white, true});
                }
            }
        }
    }
}

}  // namespace

void label_melbourne(World& world, int street_y, std::span<const StreetCorner> corners, std::span<const TramStopSign> stops) {
    for (const StreetCorner& c : corners) {
        corner(world, street_y, c);
    }
    for (const TramStopSign& stop : stops) {
        tram_stop(world, street_y, stop);
    }
    // A guide on a stand near the middle of the region, wherever there is a free footpath.
    const int x0 = world.x0() + region_size / 2, z0 = world.z0() + region_size / 2;
    bool placed = false;
    for (int ring = 4; ring < 90 && !placed; ++ring) {
        for (int step = -ring; step <= ring && !placed; ++step) {
            placed = book(world, x0 + ring, street_y + 1, z0 + step, Dir::west, names::australia::guide());
        }
    }
    fill_blanks(world, names::at(0, names::australia::kMelbourneX, 0, names::australia::kMelbourneZ), "Melbourne");
}
