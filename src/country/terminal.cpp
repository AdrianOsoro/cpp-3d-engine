// The airport's terminal: a tall hall towards the road, a ground floor with check-in, security and baggage reclaim, a
// departure lounge above it that is level with the aircraft, and a viewing floor under the roof.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <string>

#include "country/airport_plan.hpp"
#include "country/airsea_kit.hpp"

namespace airsea {

namespace {

constexpr int kEast = kTerminalLength - 1, kAirside = kTerminalDepth - 1;
constexpr int kBack = 10;       // the wall between the hall and the rooms behind it; the upper floor starts here
constexpr int kViewing = 11;    // height of the viewing floor
constexpr int kViewFrom = 40, kViewTo = 92;
constexpr int kBay = 6;         // between the columns outside
constexpr int kEavesFront = -5, kEavesBack = 24;

struct Look {
    std::string column, trim, accent, floor, upper_floor, seat;
    int roof;  // 0 one long arch, 1 a row of arches, 2 a rising wing
};

class Terminal {
public:
    Terminal(const Draft& draft, std::uint64_t seed) : d_(draft), seed_(seed) {
        static const std::array<Look, 4> kLooks{
            Look{"white_concrete", "light_gray_concrete", "blue_concrete", "polished_diorite", "light_blue_terracotta", "blue_wool", 0},
            Look{"smooth_quartz", "gray_concrete", "orange_concrete", "smooth_stone", "stripped_oak_wood[axis=x]", "gray_wool", 1},
            Look{"light_gray_concrete", "white_concrete", "red_concrete", "polished_andesite", "gray_wool", "red_wool", 2},
            Look{"white_concrete", "stripped_birch_wood[axis=x]", "cyan_concrete", "smooth_quartz", "stripped_birch_wood[axis=x]", "cyan_wool", 1}};
        look_ = kLooks[static_cast<std::size_t>(seed % kLooks.size())];
    }

    void build() {
        d_.clear(0, 1, 0, kEast, 24, kAirside);
        floors();
        outer_walls();
        roof();
        ground_floor();
        lounge();
        viewing_floor();
        entrance();
    }

private:
    // The underside of the roof in half blocks above the ground.
    int roof_half(int x, int z) const {
        const double across = static_cast<double>(z - kEavesFront) / (kEavesBack - kEavesFront);
        double h = 0;
        switch (look_.roof) {
            case 0: h = 14.5 + 4.5 * std::sin(std::numbers::pi * across); break;
            case 1: h = 15 + 3.2 * std::abs(std::sin(std::numbers::pi * (x + 11) / 22.0)) + 0.8 * std::sin(std::numbers::pi * across); break;
            default: h = 20 - 6 * smooth(across) + 1.0 * std::sin(std::numbers::pi * x / kEast); break;
        }
        return static_cast<int>(std::lround(2 * h));
    }

    void floors() {
        const Mix ground = Mix(d_.id(look_.floor));
        d_.box(0, 0, 0, kEast, 0, kAirside, ground);
        // A darker line leads the way through the hall.
        d_.box(4, 0, 4, kEast - 4, 0, 4, look_.accent);
        d_.box(0, kUpperFloor, kBack, kEast, kUpperFloor, kAirside, "smooth_quartz");
        d_.box(1, kUpperFloor, kBack + 1, kEast - 1, kUpperFloor, kAirside - 1, look_.upper_floor);
        d_.box(kViewFrom, kViewing, kBack + 2, kViewTo, kViewing, kAirside, "smooth_quartz");
        d_.box(kViewFrom + 1, kViewing, kBack + 3, kViewTo - 1, kViewing, kAirside - 1, "stripped_spruce_wood[axis=x]");
    }

    // Glass between columns that stand one block out, with a base, a band at each floor and a deep frame at the top.
    void glazing(int x, int z, bool front_side, bool column, int top) {
        for (int y = 1; y <= top; ++y) {
            const bool band = y == kUpperFloor || y == kViewing;
            if (column) {
                d_.put(x, y, z, look_.column);
            } else if (y == 1) {
                d_.put(x, y, z, "polished_andesite");
            } else if (band) {
                d_.put(x, y, z, look_.trim);
            } else {
                d_.put(x, y, z, front_side ? "light_blue_stained_glass" : y > kUpperFloor ? "glass" : (y == 2 || y == 4) ? "light_gray_concrete" : "gray_stained_glass");
            }
        }
    }

    void outer_walls() {
        for (int x = 0; x <= kEast; ++x) {
            const bool column = x % kBay == 0 || x == kEast;
            glazing(x, 0, true, column, roof_half(x, 0) / 2 - 1);
            glazing(x, kAirside, false, column, roof_half(x, kAirside) / 2 - 1);
            if (column) {
                d_.box(x, 1, -1, x, roof_half(x, -1) / 2 - 1, -1, look_.column);
                d_.put(x, 1, -1, "polished_andesite");
                d_.box(x, 1, kAirside + 1, x, roof_half(x, kAirside + 1) / 2 - 1, kAirside + 1, look_.column);
                d_.put(x, 1, kAirside + 1, "polished_andesite");
            }
        }
        for (int z = 1; z < kAirside; ++z) {
            for (const int x : {0, kEast}) {
                glazing(x, z, true, z % kBay == 0, roof_half(x, z) / 2 - 1);
            }
        }
    }

    void roof() {
        const BlockId full = d_.id("white_concrete"), low = d_.id("smooth_quartz_slab[type=bottom]"), high = d_.id("smooth_quartz_slab[type=top]");
        const BlockId rim = d_.id(look_.accent), glass = d_.id("light_blue_stained_glass"), under = d_.id("light_gray_concrete");
        const BlockId seam_low = d_.id("light_gray_concrete_slab[type=bottom]");
        for (int x = -3; x <= kEast + 3; ++x) {
            for (int z = kEavesFront; z <= kEavesBack; ++z) {
                const int half = roof_half(x, z);
                const bool edge = x == -3 || x == kEast + 3 || z == kEavesFront || z == kEavesBack;
                // One and a half blocks thick, or a block and a slab, so the curve has steps of half a block.
                const bool seam = x % kBay == 0;  // where two sheets of the roof meet
                if (half % 2 == 0) {
                    d_.put(x, half / 2, z, edge ? rim : full);
                    d_.put(x, half / 2 + 1, z, seam ? seam_low : low);
                } else {
                    d_.put(x, half / 2, z, high);
                    d_.put(x, half / 2 + 1, z, edge ? rim : seam ? under : full);
                }
                const bool skylight = z >= 3 && z <= 6 && x > 2 && x < kEast - 2 && x % kBay != 0 && x % kBay != 5;
                if (skylight) {
                    d_.put(x, half / 2, z, glass);
                    d_.put(x, half / 2 + 1, z, air);
                } else if (!edge && x % kBay == 0) {
                    d_.put(x, half / 2 - (half % 2 == 0 ? 1 : 0), z, under);  // ribs seen from below
                }
            }
        }
        // Lamps hang in the hall.
        for (int x = 9; x < kEast; x += 12) {
            const int y = roof_half(x, 7) / 2 - 1;
            d_.put(x, y, 7, "iron_chain[axis=y]");
            d_.put(x, y - 1, 7, "iron_chain[axis=y]");
            d_.put(x, y - 2, 7, "sea_lantern");
        }
    }

    // A wall with a door-sized gap wherever `gaps` says so.
    void inner_wall(int x0, int z0, int x1, int z1, int height, std::string_view block) const { d_.box(x0, 1, z0, x1, height, z1, block); }

    void ceiling_lights(int x0, int z0, int x1, int z1, int y) const {
        for (int x = x0; x <= x1; x += 6) {
            for (int z = z0; z <= z1; z += 5) {
                d_.put(x, y, z, "sea_lantern");
            }
        }
    }

    // Stairs up from the block at y with rails round the opening above.
    void staircase(int x, int y, int z, Dir up, int rise, int width) const {
        const int top = y + rise;
        const Dir right = turn(up, 1);
        d_.stairs_up(x, y, z, up, rise, width, "smooth_quartz", "smooth_quartz");
        for (int i = 0; i < rise; ++i) {
            const int cx = x + dx(up) * i, cz = z + dz(up) * i;
            for (const int side : {-1, width}) {
                const int sx = cx + dx(right) * side, sz = cz + dz(right) * side;
                if (d_.empty(sx, top + 1, sz) && !d_.empty(sx, top, sz)) {
                    d_.put(sx, top + 1, sz, "light_blue_stained_glass_pane");
                }
            }
        }
        for (int side = 0; side < width; ++side) {
            const int bx = x + dx(right) * side, bz = z + dz(right) * side;
            if (!d_.empty(bx, top, bz)) {
                d_.put(bx, top + 1, bz, "light_blue_stained_glass_pane");
            }
        }
    }

    void ground_floor() {
        // The wall behind the hall, in panels, with a band of the terminal's colour.
        for (int x = 1; x < kEast; ++x) {
            d_.box(x, 1, kBack, x, 4, kBack, x % kBay == 0 ? look_.column : "white_terracotta");
            d_.put(x, 4, kBack, look_.accent);
        }
        check_in(9, 58);
        baggage_hall(1, 58);
        security(60, 75);
        reclaim(77, 116);
        toilets(118, 130);
        hall_furniture();
    }

    void check_in(int from, int to) {
        for (int x = from; x + 3 <= to; x += 4) {
            const int desk = (x - from) / 4;
            // A counter, the belt beside it, and a screen above.
            d_.put(x, 1, kBack - 2, "smooth_quartz");
            d_.put(x + 1, 1, kBack - 2, "smooth_quartz");
            d_.put(x, 2, kBack - 2, "heavy_weighted_pressure_plate[power=0]");
            d_.put(x + 2, 1, kBack - 2, "polished_blackstone_slab[type=bottom]");
            d_.put(x + 2, 1, kBack - 1, "polished_blackstone_slab[type=bottom]");
            d_.put(x + 3, 1, kBack - 2, look_.accent);
            d_.put(x + 2, 1, kBack, "polished_blackstone_slab[type=bottom]");
            d_.put(x, 3, kBack, "black_concrete");
            d_.put(x + 1, 3, kBack, desk % 3 == 0 ? "sea_lantern" : "black_concrete");
            if (desk % 2 == 0) {
                d_.put(x + 2, 1, kBack - 2, desk % 4 == 0 ? "brown_shulker_box[facing=up]" : "barrel[facing=up,open=false]");
            }
        }
        // Ropes for the queues.
        for (int x = from; x < to; x += 8) {
            for (int z = 5; z <= 6; ++z) {
                d_.box(x, 1, z, x + 5, 1, z, z == 5 ? "air" : "polished_blackstone_wall");
            }
        }
    }

    void baggage_hall(int from, int to) {
        d_.box(to + 1, 1, kBack + 1, to + 1, 4, kAirside - 1, "light_gray_concrete");
        // One long belt with bags on it, fed from the desks.
        d_.box(from + 3, 1, 13, to - 4, 1, 13, "polished_blackstone_slab[type=bottom]");
        for (int x = 11; x < to; x += 4) {
            d_.box(x, 1, kBack + 1, x, 1, 12, "polished_blackstone_slab[type=bottom]");
        }
        static constexpr std::array kBags{"brown_shulker_box[facing=up]", "gray_shulker_box[facing=up]", "red_shulker_box[facing=up]", "barrel[facing=up,open=false]", "blue_shulker_box[facing=up]"};
        for (int x = from + 4; x < to - 4; ++x) {
            if (const auto roll = hash_at(seed_, x, 1, 13); roll % 3 == 0) {
                d_.put(x, 2, 13, kBags[static_cast<std::size_t>(roll / 8 % kBags.size())]);
            }
        }
        // Carts waiting to be loaded, and doors out to the apron.
        for (int x = from + 6; x + 4 < to; x += 9) {
            for (int i = 0; i < 3; ++i) {
                d_.put(x + i, 1, 17, "gray_concrete_slab[type=top]");
                if (hash_at(seed_, x + i, 2, 17) % 4 != 0) {
                    d_.put(x + i, 2, 17, kBags[static_cast<std::size_t>(hash_at(seed_, x + i, 3, 17) % kBags.size())]);
                }
            }
            d_.clear(x, 1, kAirside, x + 2, 3, kAirside);
            d_.box(x, 4, kAirside, x + 2, 4, kAirside, "yellow_concrete");
        }
        d_.clear(from + 3, 1, kBack, from + 3, 2, kBack);  // a door for the staff
        ceiling_lights(from + 4, 12, to - 2, 19, kUpperFloor);
    }

    void security(int from, int to) {
        d_.clear(from, 1, kBack, to, 3, kBack);
        // Three lanes, each with an arch to walk through and a belt with a scanner.
        for (int x = from; x <= to; x += 5) {
            d_.box(x, 1, kBack, x, 3, kBack, "light_gray_concrete");
        }
        for (int lane = 0; lane < 3; ++lane) {
            const int x = from + 1 + lane * 5;
            d_.box(x, 1, kBack - 1, x, 1, kBack + 3, "polished_blackstone_slab[type=bottom]");
            d_.box(x, 1, kBack + 1, x, 2, kBack + 1, "gray_concrete");
            d_.put(x, 3, kBack + 1, "light_gray_concrete_slab[type=bottom]");
            d_.box(x + 1, 1, kBack + 1, x + 1, 3, kBack + 1, "white_concrete");
            d_.box(x + 3, 1, kBack + 1, x + 3, 3, kBack + 1, "white_concrete");
            d_.put(x + 2, 3, kBack + 1, "white_concrete");
        }
        d_.box(to + 1, 1, kBack + 1, to + 1, 4, kAirside - 1, "light_gray_concrete");
        ceiling_lights(from + 3, 14, to, 20, kUpperFloor);
        staircase(from + 4, 0, kBack + 6, Dir::east, kUpperFloor, 3);
    }

    void reclaim(int from, int to) {
        // Two loops of belt with bags going round.
        for (const int x0 : {from + 5, from + 20}) {
            d_.box(x0, 1, 13, x0 + 9, 1, 16, "polished_blackstone_slab[type=bottom]");
            d_.box(x0 + 1, 1, 14, x0 + 8, 2, 15, "light_gray_concrete");
            d_.box(x0 + 3, 3, 14, x0 + 6, 3, 15, "black_concrete");
            d_.put(x0 + 4, 3, 14, "sea_lantern");
            for (int x = x0; x <= x0 + 9; ++x) {
                for (const int z : {13, 16}) {
                    if (hash_at(seed_, x, 5, z) % 3 == 0) {
                        d_.put(x, 2, z, hash_at(seed_, x, 6, z) % 2 == 0 ? "brown_shulker_box[facing=up]" : "gray_shulker_box[facing=up]");
                    }
                }
            }
        }
        d_.box(to + 1, 1, kBack + 1, to + 1, 4, kAirside - 1, "light_gray_concrete");
        // Down from the lounge, in through a door from the apron, out through customs.
        staircase(to - 1, 0, kBack + 8, Dir::west, kUpperFloor, 2);
        d_.clear(from + 14, 1, kAirside, from + 15, 3, kAirside);
        d_.box(from + 13, 1, kAirside, from + 13, 4, kAirside, "green_concrete");
        d_.box(from + 16, 1, kAirside, from + 16, 4, kAirside, "green_concrete");
        d_.clear(from + 16, 1, kBack, from + 18, 3, kBack);
        d_.box(from + 15, 1, kBack, from + 15, 4, kBack, "green_concrete");
        d_.box(from + 19, 1, kBack, from + 19, 4, kBack, "red_concrete");
        ceiling_lights(from + 3, 12, to - 3, 19, kUpperFloor);
    }

    void toilets(int from, int to) {
        const int middle = (from + to) / 2;
        d_.box(from, 0, kBack + 1, to, 0, kAirside - 1, "white_concrete");
        d_.box(middle, 1, kBack + 1, middle, 4, kAirside - 1, "light_blue_terracotta");
        for (const int x0 : {from, middle + 1}) {
            d_.clear(x0 + 1, 1, kBack, x0 + 1, 2, kBack);
            d_.put(x0 + 1, 3, kBack, x0 == from ? "blue_concrete" : "pink_concrete");
            for (int z = 13; z < kAirside - 1; z += 3) {
                // A cubicle with its door, and a basin opposite.
                const int wall = x0 + 3;
                d_.box(wall, 1, z - 1, x0 + 5, 3, z - 1, "white_terracotta");
                d_.box(wall, 1, z, wall, 3, z + 1, "white_terracotta");
                d_.door(wall, 1, z, "iron_door", Dir::east);
                d_.clear(wall, 1, z, wall, 2, z);
                d_.put(x0 + 5, 1, z, "smooth_quartz_stairs[facing=east,half=bottom]");
                d_.put(x0, 1, z, "smooth_quartz_slab[type=top]");
                d_.put(x0, 2, z, "tripwire_hook[facing=east,attached=false,powered=false]");
            }
        }
        ceiling_lights(from + 2, 12, to, 19, kUpperFloor);
    }

    void seats(int x, int y, int z, int length, bool facing_south) const {
        const std::string chair = std::format("{}_stairs[facing={},half=bottom]", look_.seat, facing_south ? "north" : "south");
        d_.box(x, y, z, x + length - 1, y, z, chair);
    }

    void plant_tub(int x, int y, int z) const {
        d_.put(x, y, z, look_.column);
        d_.put(x, y + 1, z, "azalea_leaves[persistent=true]");
    }

    // A small shop or cafe between two side walls, open to the front.
    void shop(int x0, int y, int z0, int x1, int z1, std::string_view colour, int kind) const {
        const std::string fascia = std::format("{}_concrete", colour);
        d_.walls(x0, y, z0, x1, y + 3, z1, "white_terracotta");
        d_.clear(x0 + 1, y, z1, x1 - 1, y + 2, z1);
        d_.box(x0, y + 3, z1, x1, y + 3, z1, fascia);
        d_.box(x0, y + 4, z0, x1, y + 4, z1, "smooth_quartz_slab[type=bottom]");
        d_.put((x0 + x1) / 2, y + 3, (z0 + z1) / 2, "sea_lantern");
        for (int x = x0 + 1; x < x1; ++x) {
            if (kind == 0) {
                d_.put(x, y, z0 + 1, "bookshelf");
                d_.put(x, y + 1, z0 + 1, x % 2 == 0 ? "bookshelf" : "chiseled_bookshelf[facing=south]");
            } else if (kind == 1) {
                d_.put(x, y, z0 + 1, x % 2 == 0 ? "smoker[facing=south,lit=false]" : "barrel[facing=south,open=false]");
                d_.put(x, y + 1, z0 + 1, "potted_fern");
            } else {
                static constexpr std::array kGoods{"purple_stained_glass", "yellow_glazed_terracotta", "magenta_wool", "honeycomb_block", "lime_wool"};
                d_.put(x, y, z0 + 1, "smooth_quartz");
                d_.put(x, y + 1, z0 + 1, kGoods[static_cast<std::size_t>(x) % kGoods.size()]);
            }
        }
        d_.box(x1 - 2, y, z1 - 1, x1 - 1, y, z1 - 1, kind == 1 ? "stripped_spruce_wood[axis=x]" : "smooth_quartz");
    }

    void hall_furniture() {
        shop(80, 1, 6, 88, 9, "orange", 1);
        shop(100, 1, 6, 107, 9, "light_blue", 0);
        shop(109, 1, 6, 116, 9, "purple", 2);
        for (int x = 62; x <= 74; x += 6) {
            seats(x, 1, 2, 4, false);
        }
        for (int x = 80; x < 118; x += 9) {
            seats(x, 1, 2, 5, false);
            plant_tub(x + 6, 1, 2);
        }
        // The information desk, and the big board of flights over it.
        d_.walls(50, 1, 2, 54, 1, 4, look_.accent);
        d_.clear(51, 1, 3, 53, 1, 3);
        d_.clear(52, 1, 4, 52, 1, 4);
        for (int x = 62; x <= 73; ++x) {
            for (int y = 6; y <= 9; ++y) {
                const bool row = y % 2 == 0;
                d_.put(x, y, kBack, x == 62 || x == 73 ? "gray_concrete" : row && hash_at(3, x, y, 0) % 4 != 0 ? "ochre_froglight[axis=y]" : "black_concrete");
            }
        }
        // Bags on trolleys near the doors.
        for (const int x : {14, 38, 88, 112}) {
            d_.put(x, 1, 1, "iron_bars");
            d_.put(x + 1, 1, 1, "brown_shulker_box[facing=up]");
        }
        // Self-service machines.
        for (int x = 16; x < 48; x += 5) {
            d_.put(x, 1, 2, "polished_deepslate");
            d_.put(x, 2, 2, "observer[facing=south,powered=false]");
        }
    }

    void lounge() {
        const int y = kUpperFloor + 1;
        // A glass rail above the hall; the flight board stands in it.
        for (int x = 1; x < kEast; ++x) {
            if (d_.empty(x, y, kBack)) {
                d_.put(x, y, kBack, "light_blue_stained_glass_pane");
            }
        }
        shop(6, y, 11, 16, 14, "yellow", 2);
        shop(18, y, 11, 26, 14, "red", 1);
        shop(28, y, 11, 35, 14, "light_blue", 0);
        shop(96, y, 11, 106, 14, "purple", 2);
        shop(118, y, 11, 127, 14, "orange", 1);
        const auto seat_rows = [&](int from, int to) {
            for (int x = from; x + 3 <= to; x += 5) {
                seats(x, y, 17, 4, false);
                seats(x, y, 18, 4, true);
            }
            plant_tub(to + 1, y, 17);
        };
        seat_rows(30, 45);
        seat_rows(76, 90);
        seat_rows(2, 14);
        seat_rows(119, 127);
        // Desks where boarding passes are checked, each beside its gate with the number on the wall.
        int number = 1;
        for (const StandPlan& stand : kStands) {
            const int x = stand.x - kTerminalX - 8;
            if (stand.bridge) {
                d_.box(x - 1, y, kAirside, x + 2, y + 3, kAirside, look_.accent);
                d_.clear(x, y, kAirside, x + 1, y + 2, kAirside);
                d_.put(x + 4, y, kAirside - 2, "smooth_quartz");
                d_.put(x + 5, y, kAirside - 2, "smooth_quartz");
                d_.put(x + 4, y + 1, kAirside - 2, "heavy_weighted_pressure_plate[power=0]");
                d_.write(x + 4, y + 6, kAirside + 1, std::to_string(number), look_.accent, true);
            }
            ++number;
        }
        // Tables outside the cafe.
        for (int x = 18; x <= 26; x += 4) {
            d_.put(x, y, 16, "spruce_fence");
            d_.put(x, y + 1, 16, "spruce_pressure_plate[powered=false]");
            d_.put(x - 1, y, 16, "spruce_stairs[facing=west,half=bottom]");
            d_.put(x + 1, y, 16, "spruce_stairs[facing=east,half=bottom]");
        }
        for (int x = 8; x < kEast; x += 9) {
            const int top = x > kViewFrom - 2 && x < kViewTo + 2 ? kViewing : roof_half(x, 16) / 2;
            d_.put(x, top - (top == kViewing ? 0 : 1), 16, "sea_lantern");
        }
    }

    void viewing_floor() {
        const int y = kViewing + 1;
        for (int x = kViewFrom; x <= kViewTo; ++x) {
            d_.put(x, y, kBack + 2, "light_blue_stained_glass_pane");
        }
        for (int z = kBack + 2; z < kAirside; ++z) {
            d_.put(kViewFrom, y, z, "light_blue_stained_glass_pane");
            d_.put(kViewTo, y, z, "light_blue_stained_glass_pane");
        }
        // Columns carry it.
        for (int x = kViewFrom; x <= kViewTo; x += 13) {
            d_.box(x, kUpperFloor + 1, kBack + 2, x, kViewing - 1, kBack + 2, look_.column);
        }
        staircase(68, kUpperFloor, 13, Dir::west, kViewing - kUpperFloor, 2);
        for (int x = kViewFrom + 4; x < kViewTo - 3; x += 8) {
            // A telescope on its post, and somewhere to sit behind it.
            d_.put(x, y, kAirside - 1, "polished_deepslate_wall");
            d_.put(x, y + 1, kAirside - 1, "waxed_lightning_rod[facing=south]");
            if (x < 60 || x > 70) {
                seats(x + 2, y, kAirside - 4, 4, false);
            }
        }
        plant_tub(kViewFrom + 1, y, kAirside - 2);
        plant_tub(kViewTo - 1, y, kAirside - 2);
        for (int x = kViewFrom + 6; x < kViewTo; x += 10) {
            d_.put(x, roof_half(x, 17) / 2 - 1, 17, "sea_lantern");
        }
    }

    void entrance() {
        // Openings two bays apart with a frame in the terminal's colour; the doors have slid open.
        for (int x = 9; x < kEast - 4; x += 24) {
            d_.box(x - 1, 1, 0, x + 3, 4, 0, look_.accent);
            d_.clear(x, 1, 0, x + 2, 3, 0);
            d_.clear(x, 1, -1, x + 2, 3, -1);
            d_.put(x + 1, 4, 0, "sea_lantern");
        }
    }

    const Draft& d_;
    std::uint64_t seed_;
    Look look_;
};

}  // namespace

void build_terminal(const Draft& draft, std::uint64_t seed) { Terminal(draft, seed).build(); }

}  // namespace airsea
