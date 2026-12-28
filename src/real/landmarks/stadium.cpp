// Stadiums that the map draws as a ring round their field: seats that climb from the fence to the back wall, gates through
// them on all sides, and a roof over the upper rows. The Melbourne Cricket Ground is the largest.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "real/landmarks/landmarks.hpp"
#include "real/landmarks/pieces.hpp"

namespace real::built {

namespace {

constexpr int kLeastRing = 6000;  // blocks of ground; smaller rings are courtyards
constexpr int kUnderRoof = 6;     // from the last row to the roof

bool is_ring(const Building& b, int area) { return (b.sort == "stadium" || b.sort == "grandstand") && !b.outline.holes.empty() && area >= kLeastRing; }

// The parts of one stadium share its name.
const Building* ring_of(const Job& j) {
    if (j.lowest == 0) {
        return is_ring(j.b, j.shape.area) ? &j.b : nullptr;
    }
    for (const Building& b : j.tile.buildings) {
        if (!j.b.name.empty() && b.name == j.b.name && b.from < 3 && is_ring(b, kLeastRing)) {
            return &b;
        }
    }
    return nullptr;
}

double edge_of(const Line& ring, int x, int z) { return distance_to(ring, x + 0.5, z + 0.5); }

const Line& field_of(const Building& ring) {
    return *std::ranges::max_element(ring.outline.holes, {}, [](const Line& hole) {
        const auto [low, high] = std::ranges::minmax(hole, {}, &Metres::x);
        return high.x - low.x;
    });
}

// Six round the ground, 85 m with their frames, 4.2 m thick at the foot and 2 m at the top (mcg.org.au). Where round it they
// stand is not in the map: evenly spread is a guess.
void light_towers(Job& j, const Frame& f) {
    constexpr int kTowers = 6, kPole = 75, kFrame = 10;
    const BlockId steel = j.id("light_gray_concrete"), rim = j.id("gray_concrete"), lamp = j.id("sea_lantern");
    for (int n = 0; n < kTowers; ++n) {
        const double turn = (n + 0.5) / kTowers * 2 * std::numbers::pi, ax = std::cos(turn), az = std::sin(turn);
        double r = 60;
        while (r < 200 && (holds({j.b.outline.outer, {}}, f.cx + ax * (r + 1), f.cz + az * (r + 1)))) {
            r += 1;
        }
        const Point foot{f.cx + ax * (r + 4), f.cz + az * (r + 4)};
        const int ground = ground_y(j.tile, static_cast<int>(foot.x), static_cast<int>(foot.z));
        each_column(j.world, foot, 8, [&](int x, int z) {
            const double px = x + 0.5 - foot.x, pz = z + 0.5 - foot.z, off = std::hypot(px, pz), ahead = px * ax + pz * az, side = std::abs(-px * az + pz * ax);
            for (int h = 0; h <= kPole; ++h) {
                if (off <= std::max(0.75, 2.1 - 1.1 * h / kPole)) {
                    j.world.set(x, ground + h, z, steel);
                }
            }
            for (int h = kPole; h <= kPole + kFrame && std::abs(ahead) < 0.72 && side < 6; ++h) {
                const bool edge = side > 5 || h == kPole || h == kPole + kFrame;
                j.world.set(x, ground + h, z, edge ? rim : lamp);
            }
        });
    }
}

}  // namespace

bool build_stadium(Job& j) {
    const Building* ring = ring_of(j);
    if (ring == nullptr) {
        return false;
    }
    const Line& field = field_of(*ring);
    int roof = j.high;
    for (const Building& b : j.tile.buildings) {
        roof = !j.b.name.empty() && b.name == j.b.name ? std::max(roof, static_cast<int>(std::lround(b.height))) : roof;
    }
    World& w = j.world;
    const Shape& s = j.shape;
    const BlockId white = j.id("white_concrete"), grey = j.id("light_gray_concrete"), dark = j.id("gray_concrete"), glass = j.id("light_blue_stained_glass"), lamp = j.id("sea_lantern");
    const auto each = [&](const auto& act) {
        for (int z = std::max(s.z0, w.z0()); z < std::min(s.z0 + s.d, w.z0() + region_size); ++z) {
            for (int x = std::max(s.x0, w.x0()); x < std::min(s.x0 + s.w, w.x0() + region_size); ++x) {
                if (s.cell(x, z) != Cell::outside) {
                    act(x, z);
                }
            }
        }
    };
    if (j.lowest > 0) {
        // Parts in the air are the roof. What lies lower is rows of seats, which the ring has built already.
        if (j.lowest >= roof / 2) {
            each([&](int x, int z) {
                const bool rib = (x + z) % 9 == 0;
                w.set(x, j.base + j.high, z, s.cell(x, z) == Cell::wall ? grey : white);
                if (s.cell(x, z) == Cell::wall || rib) {
                    w.set(x, j.base + j.high - 1, z, s.cell(x, z) == Cell::wall && !rib ? white : (x - z) % 6 == 0 ? lamp : grey);
                }
            });
        }
        return true;
    }
    const Frame f = frame_of(j.b.outline);
    const int back = std::max(5, roof - kUnderRoof);
    constexpr int kGates = 16, kSectors = 48, kFence = 1, kGateHigh = 4;
    const BlockId seats[]{j.id("blue_concrete"), j.id("light_blue_concrete"), j.id("light_gray_concrete")};
    const auto in_turn = [&](int x, int z, int n) {
        const double turn = (std::atan2(z + 0.5 - f.cz, x + 0.5 - f.cx) / (2 * std::numbers::pi) + 1) * n;
        return std::abs(turn - std::round(turn)) / n * 2 * std::numbers::pi * std::hypot(x + 0.5 - f.cx, z + 0.5 - f.cz);
    };
    each([&](int x, int z) {
        const double in = edge_of(field, x, z), out = edge_of(j.b.outline.outer, x, z), part = in / std::max(1.0, in + out);
        const int rise = std::clamp(static_cast<int>(1 + part * back), 1, back);
        const bool wall = s.cell(x, z) == Cell::wall && out < in, gate = in_turn(x, z, kGates) < 1.6, aisle = in_turn(x, z, kSectors) < 0.8, landing = std::abs(part - 0.5) < 0.03;
        const int top = wall ? back + 2 : rise;
        for (int h = 0; h <= top; ++h) {
            BlockId what = h == top && !wall ? (aisle || landing ? grey : in < kFence + 1 ? white : seats[(static_cast<int>(part * 9)) % 3]) : dark;
            if (wall) {
                what = h % 6 == 0 || in_turn(x, z, kSectors) < 0.8 ? white : glass;
            }
            if (gate && h > 0 && h <= kGateHigh) {
                what = air;
            } else if (gate && h == kGateHigh + 1 && !wall && h < top) {
                what = (x + z) % 5 == 0 ? lamp : grey;
            }
            w.set(x, j.base + h, z, what);
        }
    });
    // Mown grass up to the fence: nothing grows between the boundary and the seats. plant_trees keeps away by itself.
    const Outline inside{field, {}};
    constexpr int kShrubs = 4;
    for (int z = std::max(s.z0, w.z0()); z < std::min(s.z0 + s.d, w.z0() + region_size); ++z) {
        for (int x = std::max(s.x0, w.x0()); x < std::min(s.x0 + s.w, w.x0() + region_size); ++x) {
            const int y = ground_y(j.tile, x, z);
            if (s.cell(x, z) != Cell::outside || !holds(inside, x + 0.5, z + 0.5)) {
                continue;
            }
            for (int h = 1; h <= kShrubs; ++h) {
                const std::string_view state = w.state(w.get(x, y + h, z));
                if (state.contains("grass") || state.contains("fern") || state.contains("leaves") || state.contains("bush") || state.contains("tulip") || state.contains("daisy") || state.contains("poppy") || state.contains("dandelion") || state.contains("azalea") || state.contains("allium") || state.contains("orchid") || state.contains("bluet") || state.contains("cornflower") || state.contains("lily")) {
                    w.set(x, y + h, z, air);
                }
            }
        }
    }
    if (j.b.name == "Shane Warne Stand") {
        light_towers(j, f);
    }
    return true;
}

// The halls of Melbourne Park have roofs that rise from their edges in shallow steps, carried by ribs. The survey has two of
// them as one flat outline: Rod Laver Arena in the west, white, and Margaret Court Arena in the east, in folded copper. How
// high they rise and how large the leaves are that slide apart over the courts is a guess.
void crown_arena(Job& j) {
    const bool both = j.b.name == "Margaret Court Arena", other = j.b.name == "John Cain Arena";
    if ((!both && !other) || j.lowest == 0) {
        return;
    }
    const Shape& s = j.shape;
    const Frame f = frame_of(j.b.outline);
    struct Hall {
        int x, z;
        double u;
    };
    const int deepest = std::ranges::max(s.depth);
    Hall west{0, 0, 1e9}, east{0, 0, -1e9};
    for (int z = s.z0; z < s.z0 + s.d; ++z) {
        for (int x = s.x0; x < s.x0 + s.w; ++x) {
            if (s.deep(x, z) * 20 >= deepest * 17) {
                const double u = f.u(x, z);
                west = u < west.u ? Hall{x, z, u} : west;
                east = u > east.u ? Hall{x, z, u} : east;
            }
        }
    }
    constexpr int kStep = 5, kMost = 6, kThick = 2;
    constexpr double kLong = 26, kWide = 18, kRibs = 9;
    const int top = j.base + j.high - 1, most = other ? 3 : kMost;
    const BlockId sheet = j.id("light_gray_concrete"), rib = j.id("white_concrete"), seam = j.id("gray_concrete"), fold = j.id("waxed_exposed_cut_copper"), ridge = j.id("waxed_copper_block"), leaf_sheet = j.id("smooth_stone");
    for (int z = std::max(s.z0, j.world.z0()); z < std::min(s.z0 + s.d, j.world.z0() + region_size); ++z) {
        for (int x = std::max(s.x0, j.world.x0()); x < std::min(s.x0 + s.w, j.world.x0() + region_size); ++x) {
            if (s.cell(x, z) == Cell::outside || j.field.owner(x, z) != j.index) {
                continue;
            }
            const bool copper = both && std::hypot(x - east.x, z - east.z) < std::hypot(x - west.x, z - west.z);
            const Hall& hall = copper ? east : west;
            const Turned t{{hall.x + 0.5, hall.z + 0.5}, f.ux, f.uz};
            const double u = t.u(x, z), v = t.v(x, z);
            const int rise = std::min(most, (s.deep(x, z) - 1) / kStep);
            const bool ribbed = std::abs(std::remainder(copper ? v : u, copper ? 4.0 : kRibs)) < 0.6;
            for (int h = 0; h <= rise; ++h) {
                j.world.set(x, top + h, z, copper ? (ribbed ? ridge : fold) : ribbed ? rib : sheet);
            }
            if (both && std::abs(u) < kLong && std::abs(v) < kWide) {
                const bool edge = std::abs(u) > kLong - 1.2 || std::abs(v) > kWide - 1.2;
                for (int h = 1; h <= kThick; ++h) {
                    j.world.set(x, top + rise + h, z, std::abs(u) < 0.7 ? seam : edge ? rib : copper ? fold : leaf_sheet);
                }
            }
        }
    }
}

}  // namespace real::built
