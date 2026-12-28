// The hall of Flinders Street Station: from the arch under the dome along Swanston Street, one step above the footpath, with
// the ticket gates in one line between it and the platforms, which reach out to the west.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "real/landmarks/landmarks.hpp"
#include "real/landmarks/pieces.hpp"
#include "real/rooms.hpp"

namespace real::built {

namespace {

// Measured from the middle of the dome: u along Flinders Street to the east, v away from it. The platforms start at kGates.
constexpr Turned kHall{{-2, -1}, 0.88, -0.47};
constexpr double kGates = -27, kGatesDeep = 1.42, kEastEnd = 14, kSouthEnd = kWalkTo, kNorthEnd = kWalkFrom, kLobbyEast = 7;
constexpr double kWalk = 5.5;             // of the walk behind the gates, across
constexpr double kPitch = 4, kWay = 2.2;  // from gate to gate, and the way through
constexpr int kCeiling = 6;  // the floor above lies here

bool station_at(const Field& field, const Tile& tile, int x, int z) {
    const int owner = field.owner(x, z);
    return owner >= 0 && is_flinders(tile.buildings[static_cast<std::size_t>(owner)]);
}

// Everything within `around` blocks is station too: no wall or window stands here.
bool well_inside(const Field& field, const Tile& tile, int x, int z, int around) {
    for (int a = -around; a <= around; ++a) {
        for (int b = -around; b <= around; ++b) {
            if (!station_at(field, tile, x + a, z + b)) {
                return false;
            }
        }
    }
    return true;
}

bool raised(double u, double v) {
    return u >= kGates + kGatesDeep && v >= kNorthEnd && v <= kSouthEnd && u <= (v < 9 ? kLobbyEast : kEastEnd);
}

struct Box {
    double u, v, half_u, half_v;
    std::string_view name, awning;
};
// The ticket office faces the arch; the kiosks stand in the middle of the hall.
constexpr std::array kBoxes{Box{-6, 22, 5, 2.5, "Tickets and information", "blue_wool"}, Box{-6, 45, 3, 2.5, "Coffee", "green_wool"}, Box{-6, 66, 3, 2.5, "Newspapers", "red_wool"}, Box{-6, 87, 3, 2.5, "Flowers", "yellow_wool"}};

}  // namespace

bool in_flinders_hall(int x, int z) {
    const double u = kHall.u(x, z), v = kHall.v(x, z);
    return u > kGates - 3 && u < kEastEnd + 2 && v > kNorthEnd - 2 && v < kSouthEnd + 2;
}

bool in_flinders_hall_or_walk(int x, int z) { return in_flinders_hall(x, z) || (behind_walk(x, z) <= 0 && kHall.u(x, z) < 0 && kHall.v(x, z) > kNorthEnd - 2 && kHall.v(x, z) < kSouthEnd + 2); }

double behind_walk(int x, int z) { return kGates - kWalk - kHall.u(x, z); }

Metres beyond_walk(double u, double v) {
    const double along = kGates - kWalk - u;
    return {kHall.c.x + along * kHall.ux - v * kHall.uz, kHall.c.z + along * kHall.uz + v * kHall.ux};
}

std::vector<GatePlace> gate_places() {
    std::vector<GatePlace> all;
    // The ways through begin where v + 40 is a multiple of the pitch, as they are built below.
    for (double v = std::ceil((kNorthEnd + 40) / kPitch) * kPitch - 40; v + kWay < kSouthEnd; v += kPitch) {
        all.push_back({beyond_walk(-kWalk - kGatesDeep / 2, v + kWay / 2), {-kHall.ux, -kHall.uz}, kWay});
    }
    return all;
}

void build_flinders_hall(const Job& j) {
    World& w = j.world;
    const BlockId pale = w.id("polished_diorite"), dark = w.id("polished_deepslate"), warm = w.id("polished_granite"), step = w.id(slab("smooth_stone")), cream = w.id("smooth_sandstone"), post = w.id("smooth_stone"), leaf = w.id("lime_stained_glass_pane"),
                  board = w.id("black_concrete"), lamp = w.id("sea_lantern"), blue = w.id("blue_concrete"), glass = w.id("glass"), counter = w.id("polished_blackstone");
    const auto write = [&](int x, int y, int z, Dir out, const std::string& text, Dye ink) {
        if (w.inside(x, y, z) && w.get(x, y, z) == air) {
            w.set(x, y, z, w.id("dark_oak_wall_sign[facing=" + std::string(name_of(out)) + ",waterlogged=false]"));
            w.write_on(x, y, z, sign_of(text, ink));
        }
    };
    each_column(w, {-10, 45}, 78, [&](int x, int z) {
        const double u = kHall.u(x, z), v = kHall.v(x, z);
        if (!in_flinders_hall(x, z) || !station_at(j.field, j.tile, x, z)) {
            return;
        }
        const auto put = [&](int h, BlockId b) { w.set_if_air(x, j.base + h, z, b); };
        // The little towers on the roof have only ladders, which would come down in the middle of the crowd.
        for (int h = 1; h < 11; ++h) {
            if (w.inside(x, j.base + h, z) && w.state(w.get(x, j.base + h, z)).contains("ladder")) {
                w.set(x, j.base + h, z, h == kCeiling ? w.id("light_gray_concrete") : air);
            }
        }
        const bool clear_of_walls = well_inside(j.field, j.tile, x, z, 1);
        // The line of gates: a post, a leaf of glass and the way through between two of them; the board hangs over it.
        if (u >= kGates && u < kGates + kGatesDeep && v >= kNorthEnd - 2) {
            const double along = v + 40 - std::floor((v + 40) / kPitch) * kPitch;
            put(5, board);
            if (along >= kWay) {
                put(1, post);
                put(2, post);
                put(3, leaf);
            } else {
                put(1, step);
            }
            return;
        }
        if (!raised(u, v)) {
            // Half a step wherever the hall's floor ends.
            bool beside = false;
            for (const Dir d : all_dirs) {
                beside = beside || (raised(kHall.u(x + dx(d), z + dz(d)), kHall.v(x + dx(d), z + dz(d))) && station_at(j.field, j.tile, x + dx(d), z + dz(d)));
            }
            if (beside) {
                put(1, step);
            }
            return;
        }
        if (!clear_of_walls) {
            put(1, step);  // on the threshold
            return;
        }
        // A star of dark stone under the dome, and a border and cross bands along the hall.
        const double r = std::hypot(u, v), turned = std::atan2(v, u) * 4;
        const bool lobby = r < 9;
        const double band = v + 60 - std::floor((v + 60) / 10) * 10;
        put(1, lobby ? (r > 7.6 ? dark : r < 1.5 || r < 4.6 + 2.4 * std::cos(turned) ? warm : pale) : band < 1 || u > kEastEnd - 1.2 ? dark : pale);

        // Two rows of round-looking pillars carry the roof.
        for (const double pu : {-19.0, 8.0}) {
            const double pv = std::round((v - 15) / 10) * 10 + 15;
            if (pv >= 15 && pv < kSouthEnd - 3 && std::hypot(u - pu, v - pv) < 1) {
                for (int h = 2; h < kCeiling; ++h) {
                    put(h, h == 2 ? dark : cream);
                }
                return;
            }
        }
        for (const Box& b : kBoxes) {
            const double du = std::abs(u - b.u), dv = std::abs(v - b.v);
            if (du > b.half_u + 1 || dv > b.half_v + 1) {
                continue;
            }
            const bool rim = du > b.half_u - 0.9 || dv > b.half_v - 0.9;
            if (du > b.half_u || dv > b.half_v) {
                put(5, w.id(b.awning));
            } else {
                put(5, rim ? cream : lamp);
                const bool corner = du > b.half_u - 0.9 && dv > b.half_v - 0.9, way_in = v > b.v && du < 0.8 && rim;
                if (rim && !way_in) {
                    put(2, counter);
                    put(3, corner ? cream : v < b.v && du < b.half_u - 0.9 ? air : glass);
                    put(4, corner ? cream : v < b.v && du < b.half_u - 0.9 ? air : glass);
                }
            }
            return;
        }
        // Ticket machines stand back to back in the way from the arch to the gates.
        if (std::abs(u + 14) < 0.72 && v > 16 && v < 30 && std::fmod(std::floor(v), 3.0) != 0) {
            put(2, blue);
            put(3, board);
        }
    });

    // Behind the gates a walk joins the platforms. Where it ends over the tracks it has a railing.
    const BlockId railing = w.id("iron_bars");
    each_column(w, {-10, 45}, 78, [&](int x, int z) {
        const double u = kHall.u(x, z), v = kHall.v(x, z);
        if (u < kGates - kWalk || u >= kGates || v < kNorthEnd || v > kSouthEnd + 2 || !station_at(j.field, j.tile, x, z)) {
            return;
        }
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (j.field.known(x + dx, z + dz) && j.field.owner(x + dx, z + dz) == -1) {
                    w.set_if_air(x, j.base + 1, z, railing);
                    return;
                }
            }
        }
    });

    // Under the dome the hall goes up through the next floor, with a gallery's rim and a great lamp.
    each_column(w, kHall.c, 7, [&](int x, int z) {
        const double r = std::hypot(kHall.u(x, z), kHall.v(x, z));
        if (r > 6.4 || !well_inside(j.field, j.tile, x, z, 2)) {
            return;
        }
        constexpr int kUpper = 11;
        for (int h = kCeiling; h < kUpper; ++h) {
            w.set(x, j.base + h, z, r > 5.4 ? (h == kCeiling || h == kUpper - 1 ? w.id("smooth_sandstone") : w.id("yellow_terracotta")) : air);
        }
        const bool ring = r > 2 && r < 3;
        w.set(x, j.base + kUpper, z, ring ? lamp : cream);
        if (r < 0.8) {
            for (int h = kUpper - 1; h > kUpper - 3; --h) {
                w.set(x, j.base + h, z, w.id("iron_chain[axis=y,waterlogged=false]"));
            }
            w.set(x, j.base + kUpper - 3, z, w.id("ochre_froglight[axis=y]"));
        }
    });

    // The lines that leave from here, on the boards over the gates. No times: trains come when they come.
    static constexpr std::array<std::string_view, 12> kLines{"Alamein", "Belgrave", "Craigieburn", "Frankston", "Glen Waverley", "Hurstbridge", "Lilydale", "Mernda", "Sandringham", "Upfield", "Werribee", "Williamstown"};
    for (int n = 0; n < 28; ++n) {
        const double v = kNorthEnd + 1 + n * 4.0, u = kGates + kGatesDeep + 0.9;
        const int z = static_cast<int>(std::floor(kHall.c.z + u * kHall.uz + v * kHall.ux));
        int x = static_cast<int>(std::floor(kHall.c.x + u * kHall.ux - v * kHall.uz)) + 2;
        for (int back = 0; back < 5 && w.inside(x, j.base, z); ++back, --x) {
            if (w.inside(x - 1, j.base + 5, z) && w.get(x - 1, j.base + 5, z) == board) {
                write(x, j.base + 5, z, Dir::east, n % 3 == 1 ? "To the trains" : std::string(kLines[static_cast<std::size_t>(n - n / 3) % kLines.size()]) + " line", Dye::white);
                break;
            }
        }
    }
    for (const Box& b : kBoxes) {
        const double v = b.v - b.half_v - 1.6;
        const int x = static_cast<int>(std::floor(kHall.c.x + b.u * kHall.ux - v * kHall.uz));
        int z = static_cast<int>(std::floor(kHall.c.z + b.u * kHall.uz + v * kHall.ux)) - 1;
        const BlockId awning = w.id(b.awning);
        for (int on = 0; on < 5; ++on, ++z) {
            if (w.inside(x, j.base + 5, z + 1) && w.get(x, j.base + 5, z + 1) == awning) {
                write(x, j.base + 5, z, Dir::north, std::string(b.name), Dye::white);
                break;
            }
        }
    }
}

}  // namespace real::built
