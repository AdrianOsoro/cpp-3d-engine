// An airport: runway, taxiway and apron with parked aircraft, the terminal and its road, a control tower, hangars, a
// cargo shed, a fire station and a fuel depot. airport_plan.hpp says where each part lies.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>

#include "country/airport_plan.hpp"
#include "country/airsea.hpp"
#include "country/airsea_kit.hpp"
#include "landmarks/shapes.hpp"

namespace airsea {

Lie lie_of(const Site& site) {
    Lie lie{};
    const bool east_west = site.width() >= site.depth();
    const bool front_runs_along = east_west == (site.front == Dir::north || site.front == Dir::south);  // the road is at a long side
    const bool coin = site.seed / 64 % 2 == 0;
    if (front_runs_along) {
        lie.across = opposite(site.front);
        lie.along = turn(site.front, coin ? 1 : 3);
    } else {
        lie.along = opposite(site.front);
        lie.across = turn(site.front, coin ? 1 : 3);
        lie.front_is_end = true;
    }
    const auto points = [&](Dir d) { return lie.along == d || lie.across == d; };
    lie.x = points(Dir::east) ? site.x0 : site.x1;
    lie.z = points(Dir::south) ? site.z0 : site.z1;
    lie.length = std::max(site.width(), site.depth());
    lie.depth = std::min(site.width(), site.depth());
    return lie;
}

Draft draft_of(World& world, const Site& site, const Lie& lie) {
    return Draft(world, lie.x, site.ground, lie.z, lie.along, lie.across, bounds_of(site));
}

double local_x(const Lie& lie, double wx, double wz) { return (wx - lie.x) * dx(lie.along) + (wz - lie.z) * dz(lie.along); }

namespace {

constexpr int kFenceZ = 25;
constexpr int kTowerX = 74, kTowerZ = 36;   // the middle of the control tower
constexpr int kTowerTop = 34;               // the floor of its glass room
constexpr int kHangarZ = 26, kHangarDepth = 30, kHangarHalf = 14;
constexpr std::array kHangarX{20, 52};
constexpr int kShedX = 84, kShedZ = 31;
constexpr int kFireX = 260, kFireZ = 27;
constexpr int kFuelX = 282, kFuelZ = 27;
constexpr int kPadX = 281, kPadZ = 72;      // the middle of the helicopter pad

// The painted number says which way one flies when landing towards it, in tens of degrees.
std::string_view heading(Dir d) {
    switch (d) {
        case Dir::north: return "36";
        case Dir::east: return "09";
        case Dir::south: return "18";
        case Dir::west: return "27";
    }
    return "";
}

class Airport {
public:
    Airport(World& world, const Atlas& atlas, const Site& site)
        : w_(world), atlas_(atlas), site_(site), lie_(lie_of(site)), d_(draft_of(world, site, lie_)), rng_(site.seed),
          climate_(atlas.climate((site.x0 + site.x1) / 2.0, (site.z0 + site.z1) / 2.0)), end_(lie_.length - 1) {
        gate_x_ = lie_.front_is_end ? 0 : std::clamp(static_cast<int>(local_x(lie_, site.road_x, site.road_z)), 24, end_ - 24);
    }

    void build() {
        ground();
        runway();
        taxiway();
        apron();
        landside();
        fences();
        build_terminal(d_.part(kTerminalX, 0, kTerminalZ), site_.seed / 8);
        stands();
        control_tower();
        for (std::size_t i = 0; i < kHangarX.size(); ++i) {
            hangar(kHangarX[i], i == 0);
        }
        cargo_shed();
        fire_station();
        fuel_depot();
        helicopter_pad();
        apron_vehicles();
        green();
        const bool end = lie_.front_is_end;
        const int x = gate_x_, z = end ? (kLaneFrom + kLaneTo) / 2 : 0;
        lay_drive(w_, atlas_, site_, d_.wx(x, z), d_.wz(x, z), d_.turned(end ? Dir::west : Dir::north), 3.5);
    }

private:
    AirlineLivery fleet(int number) const { return airline_livery(site_.seed / 16 + static_cast<std::uint64_t>(number) * 3); }

    void ground() {
        d_.box(0, 0, 0, end_, 0, lie_.depth - 1, turf(w_, climate_));
    }

    void runway() {
        const Mix asphalt = d_.mix({{"gray_concrete", 10}, {"cyan_terracotta", 1}});
        const int from = 5, to = end_ - 5, low = kRunway - kRunwayHalf, high = kRunway + kRunwayHalf;
        d_.box(from, 0, low, to, 0, high, asphalt);
        const BlockId white = d_.id("white_concrete"), yellow = d_.id("yellow_concrete"), rubber = d_.id("black_concrete");
        // Rubber left by thousands of landings.
        for (const int start : {kRunwayEnd + 24, end_ - kRunwayEnd - 74}) {
            for (int x = start; x < start + 50; ++x) {
                for (int z = kRunway - 5; z <= kRunway + 5; ++z) {
                    const double wear = std::sin((x - start) / 50.0 * 3.14) * (std::abs(std::abs(z - kRunway) - 2.5) < 1.6 ? 0.5 : 0.08);
                    if (unit_at(site_.seed, x, 7, z) < wear) {
                        d_.put(x, 0, z, rubber);
                    }
                }
            }
        }
        d_.box(kRunwayEnd, 0, low + 1, end_ - kRunwayEnd, 0, low + 1, Mix(white));
        d_.box(kRunwayEnd, 0, high - 1, end_ - kRunwayEnd, 0, high - 1, Mix(white));
        for (int x = kRunwayEnd + 26; x < end_ - kRunwayEnd - 26; ++x) {
            if ((x - kRunwayEnd - 26) % 12 < 7) {
                d_.put(x, 0, kRunway, white);
            }
        }
        for (const bool far : {false, true}) {
            const auto at = [&](int from_end) { return far ? end_ - from_end : from_end; };
            for (int i = 0; i < 9; ++i) {
                // The stripes at the threshold, and arrows on the strip before it that nobody may land on.
                for (int z = low + 2; z <= high - 2; ++z) {
                    if (std::abs(z - kRunway) % 3 != 0) {
                        d_.put(at(kRunwayEnd + 1 + i), 0, z, white);
                    }
                }
                if (i < 7) {
                    d_.put(at(7 + i), 0, kRunway - 7 + i, yellow);
                    d_.put(at(7 + i), 0, kRunway + 7 - i, yellow);
                }
            }
            // The number, read by someone who is about to land.
            const Draft number = far ? d_.part(end_ - (kRunwayEnd + 22), 0, kRunway + 7, Dir::north, Dir::east) : d_.part(kRunwayEnd + 22, 0, kRunway - 7, Dir::south, Dir::west);
            number.write(0, 0, 0, heading(far ? opposite(lie_.along) : lie_.along), "white_concrete", false, 2);
            for (int i = 0; i < 9; ++i) {
                for (const int side : {-1, 1}) {
                    d_.box(at(kRunwayEnd + 42 + i), 0, kRunway + side * 3, at(kRunwayEnd + 42 + i), 0, kRunway + side * 5, Mix(white));
                }
            }
            for (int z = low; z <= high; z += 2) {
                d_.put(at(kRunwayEnd), 0, z, "verdant_froglight[axis=y]");
                d_.put(at(5), 0, z, "redstone_block");
            }
            // Four lamps that show whether one comes in too high or too low.
            for (int i = 0; i < 4; ++i) {
                d_.put(at(kRunwayEnd + 34 + i), 0, high + 2, i < 2 ? "sea_lantern" : "shroomlight");
            }
        }
        for (int x = from + 1; x <= to; x += 9) {
            d_.put(x, 1, low - 1, "end_rod[facing=up]");
            d_.put(x, 1, high + 1, "end_rod[facing=up]");
        }
        windsock(d_.part(60, 0, kRunway - kRunwayHalf - 2));
        windsock(d_.part(end_ - 60, 0, kRunway - kRunwayHalf - 2));
    }

    static void windsock(const Draft& at) {
        for (int y = 1; y <= 5; ++y) {
            at.put(0, y, 0, y == 1 ? "andesite_wall" : "iron_bars");
        }
        for (int i = 1; i <= 4; ++i) {
            at.put(i, 5, 0, i % 2 == 1 ? "orange_wool" : "white_wool");
        }
    }

    void taxiway() {
        const Mix asphalt = d_.mix({{"gray_concrete", 6}, {"cyan_terracotta", 2}, {"polished_andesite", 1}});
        const BlockId line = d_.id("yellow_concrete");
        d_.box(8, 0, kTaxiway - 3, end_ - 8, 0, kTaxiway + 3, asphalt);
        for (const int x : {12, end_ / 2, end_ - 12}) {
            d_.box(x - 4, 0, kTaxiway + 4, x + 4, 0, kRunway - kRunwayHalf - 1, asphalt);
            d_.clear(x - 5, 1, kRunway - kRunwayHalf - 1, x + 5, 1, kRunway - kRunwayHalf - 1);
            d_.box(x, 0, kTaxiway, x, 0, kRunway - kRunwayHalf + 3, Mix(line));
            // Nobody crosses this double line without leave from the tower.
            d_.box(x - 4, 0, kTaxiway + 5, x + 4, 0, kTaxiway + 5, Mix(line));
            for (int i = -4; i <= 4; i += 2) {
                d_.put(x + i, 0, kTaxiway + 6, line);
            }
            d_.put(x - 5, 1, kTaxiway + 5, "red_concrete");
            d_.put(x + 5, 1, kTaxiway + 5, "red_concrete");
        }
        d_.box(12, 0, kTaxiway, end_ - 12, 0, kTaxiway, Mix(line));
        for (int x = 20; x < end_ - 16; x += 8) {
            if (std::abs(x - end_ / 2) > 5) {
                d_.put(x, 1, kTaxiway + 4, "soul_lantern[hanging=false,waterlogged=false]");
            }
        }
    }

    void apron() {
        // Large slabs of concrete with dark joints, stained where aircraft stand.
        const Mix slab = d_.mix({{"smooth_stone", 6}, {"light_gray_concrete", 1}, {"andesite", 1}});
        const BlockId joint = d_.id("andesite"), oil = d_.id("polished_andesite");
        for (int z = kFenceZ + 1; z <= kApronTo; ++z) {
            for (int x = 4; x <= end_ - 4; ++x) {
                if (z < 44 && (x > kFuelX + 14 || x < 6)) {
                    continue;
                }
                if (x % 10 == 0 || z % 10 == 0) {
                    d_.put(x, 0, z, joint);
                } else if (noise2(site_.seed, x / 5.0, z / 5.0) > 0.78 && unit_at(3, x, 1, z) < 0.6) {
                    d_.put(x, 0, z, oil);
                } else {
                    d_.put(x, 0, z, slab);
                }
            }
        }
        // The road that vehicles keep to, in front of the noses.
        for (int x = 6; x < end_ - 6; ++x) {
            if (x % 4 < 2) {
                d_.put(x, 0, kApronTo - 1, "white_concrete");
            }
        }
        for (const int x : {70, 122, 172, 204, 232, 264}) {
            floodlight(d_.part(x, 0, kNoseLine - 2), 13);
        }
    }

    void landside() {
        const Mix asphalt = d_.mix({{"polished_deepslate", 4}, {"gray_concrete", 3}, {"deepslate_tiles", 1}});
        const Mix paving = d_.mix({{"smooth_stone", 5}, {"polished_andesite", 2}, {"stone", 1}});
        const BlockId white = d_.id("white_concrete"), kerb = d_.id("polished_diorite");
        const int from = lie_.front_is_end ? 0 : 6, to = end_ - 6;
        d_.box(from, 0, kLaneFrom, to, 0, kLaneTo, asphalt);
        d_.box(from, 0, kLaneFrom - 1, to, 0, kLaneFrom - 1, Mix(kerb));
        d_.box(from, 0, kLaneTo + 1, to, 0, kLaneTo + 1, Mix(kerb));
        d_.box(6, 0, kLaneTo + 2, to, 0, kFenceZ, paving);
        d_.box(kTerminalX - 6, 0, kLaneTo + 2, kTerminalX + kTerminalLength + 5, 0, kTerminalZ - 1, paving);
        for (int x = from + 2; x < to; x += 7) {
            d_.box(x, 0, 18, x + 2, 0, 18, Mix(white));
            d_.box(x, 0, 21, x + 2, 0, 21, Mix(white));
        }
        // The car park: two rows of bays with a lane between them, except where the drive comes through.
        const int park_from = 30, park_to = end_ - 14;
        d_.box(park_from - 5, 0, 1, park_to + 5, 0, 14, asphalt);
        for (const int x : {park_from - 4, park_to + 1}) {
            d_.box(x, 0, 10, x + 3, 0, kLaneFrom - 1, asphalt);
        }
        for (int x = park_from; x + 4 <= park_to; x += 4) {
            const bool drive = !lie_.front_is_end && std::abs(x + 2 - gate_x_) < 9;
            if (drive) {
                continue;
            }
            for (const bool back : {false, true}) {
                const int z = back ? 10 : 1;
                d_.box(x, 0, z, x, 0, z + 4, Mix(white));
                if (x % 40 < 4) {
                    // Every tenth bay is a bed with a tree.
                    d_.box(x + 1, 0, z, x + 3, 0, z + 4, turf(w_, climate_));
                    if (!back || x > 40) {
                        tree(d_, x + 2, z + 2, climate_, hash_at(site_.seed, x, 0, z));
                    }
                    continue;
                }
                if (rng_.chance(0.62)) {
                    // Noses to the outer edge.
                    const Draft bay = back ? d_.part(x + 1, 0, 14, Dir::north, Dir::east) : d_.part(x + 3, 0, 1, Dir::south, Dir::west);
                    car(bay, rng_.bits());
                }
            }
        }
        hedge(d_, 1, 0, lie_.front_is_end ? end_ - 1 : gate_x_ - 5, 0);
        if (!lie_.front_is_end) {
            hedge(d_, gate_x_ + 5, 0, end_ - 1, 0);
            d_.box(gate_x_ - 3, 0, 0, gate_x_ + 3, 0, kLaneFrom - 1, asphalt);
            for (int z = 1; z < kLaneFrom; z += 5) {
                d_.box(gate_x_, 0, z, gate_x_, 0, z + 2, Mix(white));
            }
        }
        // Zebra crossings in front of the doors, and lamps.
        for (const int x : {kTerminalX + 9, kTerminalX + 57, kTerminalX + 105}) {
            for (int z = kLaneFrom; z <= kLaneTo; z += 2) {
                d_.box(x, 0, z, x + 3, 0, z, Mix(white));
            }
            if (lie_.front_is_end || std::abs(x - gate_x_) > 14) {
                d_.clear(x, 1, 10, x + 3, 4, 15);
                d_.box(x, 0, 10, x + 3, 0, 15, paving);
            }
        }
        for (int x = 14; x < to; x += 22) {
            street_lamp(d_.part(x, 0, kLaneFrom - 1), Dir::south);
        }
        // Taxis wait at the kerb, then the bus stop with its shelter.
        for (int i = 0; i < 4; ++i) {
            car(d_.part(kTerminalX + 18 + i * 7, 0, kLaneTo - 2), 8);
        }
        const int stop = kTerminalX + 74;
        bus(d_.part(stop, 0, kLaneTo - 2), site_.seed % 2 == 0 ? "red" : "green");
        for (int x = stop; x <= stop + 8; x += 4) {
            d_.box(x, 1, kLaneTo + 2, x, 3, kLaneTo + 2, "light_gray_concrete");
        }
        d_.box(stop, 4, kLaneTo + 1, stop + 8, 4, kLaneTo + 3, "smooth_stone_slab[type=bottom]");
        d_.box(stop + 1, 1, kLaneTo + 3, stop + 3, 3, kLaneTo + 3, "light_blue_stained_glass");
        d_.box(stop + 5, 1, kLaneTo + 3, stop + 7, 3, kLaneTo + 3, "light_blue_stained_glass");
        bench(d_.part(stop + 1, 0, kLaneTo + 2, Dir::west, Dir::north).part(-2, 0, 0));
        for (int x = kTerminalX + 14; x < kTerminalX + kTerminalLength; x += 12) {
            if (std::abs(x - stop - 4) > 7) {
                d_.put(x, 1, kLaneTo + 2, "polished_blackstone_wall");
            }
        }
    }

    void fences() {
        const int far = lie_.depth - 1, height = 3;
        wire_fence(d_, 0, kFenceZ, 0, far, height);
        wire_fence(d_, end_, kFenceZ, end_, far, height);
        wire_fence(d_, 0, far, end_, far, height);
        wire_fence(d_, 1, kFenceZ, kTowerX - 9, kFenceZ, height);
        wire_fence(d_, kShedX - 3, kFenceZ, kShedX - 3, kShedZ + 4, height);
        wire_fence(d_, kShedX + 33, kFenceZ, kShedX + 33, kShedZ + 4, height);
        wire_fence(d_, kShedX + 33, kFenceZ, kTerminalX - 1, kFenceZ, height);
        wire_fence(d_, kTerminalX - 1, kFenceZ, kTerminalX - 1, kTerminalZ, height);
        const int past = kTerminalX + kTerminalLength;
        wire_fence(d_, past, kFenceZ, end_, kFenceZ, height);
        wire_fence(d_, past, kFenceZ, past, kTerminalZ, height);
        // The staff's gate below the control tower: a hut and a raised barrier.
        wire_fence(d_, kTowerX + 2, kFenceZ, kShedX - 3, kFenceZ, height);
        d_.walls(kTowerX - 8, 1, kFenceZ - 1, kTowerX - 5, 3, kFenceZ + 2, "white_concrete");
        d_.box(kTowerX - 8, 2, kFenceZ - 1, kTowerX - 5, 2, kFenceZ + 2, "light_blue_stained_glass");
        d_.clear(kTowerX - 7, 1, kFenceZ, kTowerX - 6, 3, kFenceZ + 1);
        d_.clear(kTowerX - 6, 1, kFenceZ + 2, kTowerX - 6, 2, kFenceZ + 2);
        d_.box(kTowerX - 9, 4, kFenceZ - 2, kTowerX - 4, 4, kFenceZ + 3, "smooth_stone_slab[type=bottom]");
        d_.put(kTowerX - 4, 1, kFenceZ, "red_concrete");
        for (int y = 2; y <= 6; ++y) {
            d_.put(kTowerX - 4, y, kFenceZ, y % 2 == 0 ? "white_concrete" : "red_concrete");
        }
    }

    // ---- Aircraft and what serves them ----

    void jet_bridge(const StandPlan& stand) {
        const AircraftSize size = size_of(stand.kind);
        const int middle = stand.x, left = middle - 9, right = middle - 6;
        const int door = kNoseLine + size.door_x, last = stand.taken ? door + 2 : door - 3, first = kTerminalZ + kTerminalDepth;
        const auto shell = [&](int x0, int z0, int x1, int z1) {
            for (int z = z0; z <= z1; ++z) {
                for (int x = x0; x <= x1; ++x) {
                    const bool side = x == x0 || x == x1;
                    d_.put(x, kUpperFloor, z, side ? "gray_concrete" : "light_gray_concrete");
                    for (int y = kUpperFloor + 1; y <= kUpperFloor + 3; ++y) {
                        d_.put(x, y, z, !side ? "air" : y == kUpperFloor + 2 && z % 3 != 0 ? "light_blue_stained_glass" : "white_concrete");
                    }
                    d_.put(x, kUpperFloor + 4, z, z % 6 == 3 && !side ? "sea_lantern" : side ? "gray_concrete" : "white_concrete");
                }
            }
        };
        shell(left, first, right, last);
        for (int x = left; x <= right; ++x) {
            for (int y = kUpperFloor + 1; y <= kUpperFloor + 3; ++y) {
                d_.put(x, y, last, "white_concrete");
            }
        }
        if (stand.taken) {
            // The folding hood that meets the aircraft's door.
            for (int x = right; x < middle - size.door_z; ++x) {
                for (int z = door - 1; z <= door + 1; ++z) {
                    d_.put(x, kUpperFloor, z, "gray_concrete");
                    for (int y = kUpperFloor + 1; y <= kUpperFloor + 3; ++y) {
                        d_.put(x, y, z, z == door && y < kUpperFloor + 3 ? "air" : "black_wool");
                    }
                }
            }
        } else {
            for (int x = left + 1; x < right; ++x) {
                d_.box(x, kUpperFloor + 2, last, x, kUpperFloor + 3, last, "light_blue_stained_glass");
            }
        }
        // It stands on a pillar near the terminal and on wheels under its far end.
        d_.box(left + 1, 1, first + 2, left + 2, kUpperFloor - 1, first + 2, "polished_andesite");
        for (const int x : {left, right}) {
            d_.box(x, 2, last - 2, x, kUpperFloor - 1, last - 2, "yellow_concrete");
            d_.put(x, 1, last - 2, "polished_blackstone");
        }
        d_.box(left, kUpperFloor - 1, last - 2, right, kUpperFloor - 1, last - 2, "yellow_concrete");
    }

    void stands() {
        int number = 1;
        const BlockId yellow = d_.id("yellow_concrete"), red = d_.id("red_concrete");
        for (const StandPlan& stand : kStands) {
            const AircraftSize size = size_of(stand.kind);
            d_.box(stand.x, 0, kNoseLine - 1, stand.x, 0, kTaxiway, Mix(yellow));
            d_.box(stand.x - 2, 0, kNoseLine - 1, stand.x + 2, 0, kNoseLine - 1, Mix(yellow));
            // Red lines keep vehicles clear of the wings.
            for (int z = kNoseLine; z < kNoseLine + size.length + 1; ++z) {
                if (z % 3 != 0) {
                    d_.put(stand.x - std::min(size.half_span, 18) - 1, 0, z, red);
                    d_.put(stand.x + std::min(size.half_span, 18) + 1, 0, z, red);
                }
            }
            d_.part(stand.x + 4, 0, kNoseLine + size.length - 5).write(0, 0, 0, std::to_string(number), "yellow_concrete");
            if (stand.taken) {
                build_aircraft(d_.part(stand.x, 0, kNoseLine, Dir::south, Dir::west), stand.kind, fleet(number));
            }
            if (stand.bridge) {
                jet_bridge(stand);
            } else {
                // Stairs on wheels, and a covered way from the terminal's door.
                const int door = kNoseLine + size.door_x;
                d_.stairs_up(stand.x - size.door_z - 3, 0, door, Dir::east, size.floor, 1, "light_gray_concrete", "light_gray_concrete");
                d_.put(stand.x - size.door_z - 1, size.floor, door, "light_gray_concrete");
            }
            ++number;
        }
        const AircraftSize size = size_of(Aircraft::freighter);
        // Its ramp points at the shed.
        d_.box(kFreighterX, 0, kNoseLine - 2, kFreighterX, 0, kTaxiway, Mix(yellow));
        build_aircraft(d_.part(kFreighterX, 0, kNoseLine + size.length + 2, Dir::north, Dir::east), Aircraft::freighter, fleet(5));
        // Small aircraft in front of the hangars.
        int k = 0;
        for (const int x : {14, 35, 56}) {
            build_aircraft(d_.part(x, 0, 66 + k % 2 * 3, Dir::south, Dir::west), k % 2 == 0 ? Aircraft::propeller_high : Aircraft::propeller_low, fleet(k + 6));
            for (const int side : {-1, 1}) {
                d_.put(x + side * 6, 0, 68, yellow);
            }
            ++k;
        }
    }

    static void baggage_train(const Draft& at, std::uint64_t seed) {
        at.box(0, 1, 0, 1, 1, 1, "yellow_concrete");
        at.put(1, 2, 0, "yellow_concrete");
        at.put(0, 2, 0, "light_blue_stained_glass_pane");
        for (int cart = 0; cart < 3; ++cart) {
            const int x = 3 + cart * 4;
            at.box(x, 1, 0, x + 2, 1, 1, "gray_concrete_slab[type=top]");
            for (int i = 0; i < 3; ++i) {
                if (hash_at(seed, cart, i, 0) % 4 != 0) {
                    at.put(x + i, 2, i % 2, i % 2 == 0 ? "brown_shulker_box[facing=up]" : "blue_shulker_box[facing=up]");
                }
            }
            at.put(x - 1, 1, 0, "iron_chain[axis=x]");
        }
    }

    void apron_vehicles() {
        baggage_train(d_.part(160, 0, 58), site_.seed);
        baggage_train(d_.part(196, 0, 56), site_.seed / 3);
        baggage_train(d_.part(226, 0, 60, Dir::south, Dir::west), site_.seed / 5);
        // A catering lorry with its box lifted up to the rear door, and a tanker under the wing.
        lorry(d_.part(208, 0, 82, Dir::south, Dir::west), "white", "light_gray");
        const Draft tanker = d_.part(166, 0, 92);
        tanker.box(0, 1, 0, 9, 1, 2, "gray_concrete");
        tanker.box(3, 2, 0, 9, 3, 2, "white_concrete");
        tanker.box(3, 2, 0, 9, 2, 0, "orange_concrete");
        tanker.box(3, 2, 2, 9, 2, 2, "orange_concrete");
        tanker.box(3, 4, 1, 9, 4, 1, "white_concrete_slab[type=bottom]");
        tanker.box(0, 2, 0, 1, 2, 2, "orange_concrete");
        tanker.box(0, 3, 0, 1, 3, 2, "gray_stained_glass");
        // A tug that pushes aircraft back, and cones round the free stand.
        const Draft tug = d_.part(246, 0, 60);
        tug.box(-1, 1, 0, 1, 1, 4, "yellow_concrete");
        tug.box(-1, 2, 3, 1, 2, 4, "gray_stained_glass");
        tug.box(-1, 3, 3, 1, 3, 4, "yellow_concrete_slab[type=bottom]");
        for (const int x : {232, 238, 254, 260}) {
            d_.put(x, 1, 57, "orange_concrete_slab[type=bottom]");
        }
        // Crates between the shed and the freighter.
        for (int i = 0; i < 6; ++i) {
            const int x = kFreighterX - 14 + i * 5 + (i > 2 ? 4 : 0), z = kShedZ + 18 + i % 2 * 2;
            d_.box(x, 1, z, x + 1, 1 + i % 2, z + 1, i % 3 == 0 ? "barrel[facing=up,open=false]" : "stripped_spruce_log[axis=y]");
        }
    }

    // ---- Buildings ----

    void control_tower() {
        const Draft t = d_.part(kTowerX, 0, kTowerZ);  // from its middle
        const BlockId wall = t.id("white_concrete"), dark = t.id("light_gray_concrete"), glass = t.id("light_blue_stained_glass");
        // The low building round its foot.
        t.box(-7, 0, -7, 7, 0, 9, "polished_andesite");
        t.walls(-7, 1, -7, 7, 5, 9, Mix(wall));
        t.walls(-7, 1, -7, 7, 1, 9, "polished_andesite");
        for (int x = -5; x <= 5; ++x) {
            if (x % 3 != 0) {
                t.box(x, 2, -7, x, 3, -7, Mix(glass));
                t.box(x, 2, 9, x, 3, 9, Mix(glass));
            }
        }
        for (int z = -5; z <= 7; ++z) {
            if (z % 3 != 0) {
                t.box(-7, 2, z, -7, 3, z, Mix(glass));
                t.box(7, 2, z, 7, 3, z, Mix(glass));
            }
        }
        t.box(-8, 6, -8, 8, 6, 10, "light_gray_concrete");
        t.box(-7, 7, -7, 7, 7, 9, "smooth_stone_slab[type=bottom]");
        t.box(-1, 1, -7, 1, 3, -7, Mix(dark));
        t.clear(0, 1, -7, 0, 2, -7);
        for (const int x : {-5, 5}) {
            for (const int z : {-5, 7}) {
                t.put(x, 5, z, "sea_lantern");
            }
        }
        // Desks for the weather service, and a table to brief pilots at.
        t.box(-6, 1, 6, -6, 1, 8, "smooth_quartz");
        t.box(-6, 2, 6, -6, 2, 8, "black_concrete");
        t.put(-5, 1, 7, "blue_wool_stairs[facing=east,half=bottom]");
        t.box(4, 1, 6, 6, 1, 6, "stripped_spruce_wood[axis=x]");
        t.put(5, 1, 7, "blue_wool_stairs[facing=south,half=bottom]");
        t.put(6, 1, 8, "potted_fern");
        // The shaft, square with cut corners, with a dark strip up each side.
        for (int y = 1; y < kTowerTop; ++y) {
            for (int a = -3; a <= 3; ++a) {
                for (int b = -3; b <= 3; ++b) {
                    const bool edge = std::max(std::abs(a), std::abs(b)) == 3, corner = std::abs(a) == 3 && std::abs(b) == 3;
                    if (edge && !(corner && y > 6)) {
                        t.put(a, y, b, a == 0 || b == 0 ? (y % 6 == 4 ? glass : dark) : wall);
                    }
                }
            }
        }
        // The glass room: a floor that widens in three steps, slanting glass, and a roof with aerials.
        const auto disc = [&](int y, double radius, const Mix& mix, double hollow = -1) {
            for (int a = -9; a <= 9; ++a) {
                for (int b = -9; b <= 9; ++b) {
                    const double away = std::max({std::abs(a) * 1.0, std::abs(b) * 1.0, (std::abs(a) + std::abs(b)) / 1.42});
                    if (away <= radius && away > hollow) {
                        t.put(a, y, b, mix);
                    }
                }
            }
        };
        disc(kTowerTop - 2, 4.2, Mix(dark));
        disc(kTowerTop - 1, 5.2, Mix(wall));
        disc(kTowerTop, 6.2, Mix(wall));
        disc(kTowerTop, 5.2, Mix(t.id("gray_wool")));
        disc(kTowerTop + 1, 6.2, Mix(dark), 5.2);
        const Mix clear(t.id("glass"));
        disc(kTowerTop + 2, 6.2, clear, 5.2);
        disc(kTowerTop + 3, 7.2, clear, 6.2);
        disc(kTowerTop + 4, 7.2, clear, 6.2);
        disc(kTowerTop + 5, 8.2, Mix(wall));
        disc(kTowerTop + 6, 7.2, Mix(t.id("red_concrete")));
        disc(kTowerTop + 7, 6.2, Mix(t.id("smooth_stone_slab[type=bottom]")));
        for (int y = 7; y <= 13; ++y) {
            t.put(0, kTowerTop + y, 0, y < 9 ? "andesite_wall" : "iron_bars");
            if (y < 11) {
                t.put(4, kTowerTop + y, 2, "waxed_lightning_rod[facing=up]");
                t.put(-3, kTowerTop + y - 1, -3, "iron_bars");
            }
        }
        t.box(-1, kTowerTop + 11, 0, 1, kTowerTop + 11, 0, "smooth_stone_slab[type=bottom]");
        t.put(0, kTowerTop + 14, 0, "redstone_block");
        for (const auto& [a, b] : {std::pair{4, 4}, {-4, 4}, {4, -4}, {-4, -4}}) {
            t.put(a, kTowerTop + 5, b, "sea_lantern");
        }
        // Stairs wind up inside, half a block at a time, round a core with lamps in it.
        t.clear(-2, 1, -2, 2, kTowerTop, 2);
        t.box(-1, 1, -1, 1, kTowerTop - 1, 1, "light_gray_concrete");
        std::vector<std::pair<int, int>> ring;
        for (const auto& [a, b] : rectangle_ring(-2, -2, 2, 2)) {
            ring.emplace_back(a, b);
        }
        const BlockId low = t.id("smooth_stone_slab[type=bottom]"), high = t.id("smooth_stone_slab[type=top]");
        const int halves = 2 * kTowerTop;
        t.box(-1, kTowerTop, -1, 1, kTowerTop, 1, "gray_wool");
        for (std::size_t i = 0; i < static_cast<std::size_t>(halves); ++i) {
            const auto [a, b] = ring[i % ring.size()];
            t.put(a, 1 + static_cast<int>(i) / 2, b, i % 2 == 0 ? low : high);
        }
        // The floor closes the opening again wherever nobody on the stairs would hit their head.
        for (std::size_t i = 0; i < ring.size(); ++i) {
            const auto [a, b] = ring[i];
            const int height = static_cast<int>(static_cast<std::size_t>(halves) - 1 - (static_cast<std::size_t>(halves) - 1 + ring.size() - i) % ring.size());
            if (halves - height > 6) {
                t.put(a, kTowerTop, b, "gray_wool");
            }
        }
        for (int y = 5; y < kTowerTop; y += 8) {
            t.put(-1, y, 0, "sea_lantern");
            t.put(1, y + 4 < kTowerTop ? y + 4 : y, 0, "sea_lantern");
        }
        t.clear(-2, 1, -3, -2, 2, -3);  // the door at its foot, where the stairs begin
        // Desks with screens under the windows.
        for (int a = -4; a <= 4; ++a) {
            for (const int b : {-5, 5}) {
                t.put(a, kTowerTop + 1, b, a % 3 == 0 ? "smooth_quartz" : "black_concrete_slab[type=bottom]");
            }
        }
        t.put(-3, kTowerTop + 1, 4, "blue_wool_stairs[facing=north,half=bottom]");
        t.put(1, kTowerTop + 1, 4, "blue_wool_stairs[facing=north,half=bottom]");
        t.put(2, kTowerTop + 1, -4, "blue_wool_stairs[facing=south,half=bottom]");
    }

    // A tall hall with a round roof, open towards the apron. In one an airliner is being serviced.
    void hangar(int middle, bool service) {
        const Draft h = d_.part(middle - kHangarHalf, 0, kHangarZ);
        const int right = 2 * kHangarHalf, back = 0, front = kHangarDepth - 1;
        const std::string_view paint = service ? "blue" : "cyan";
        const auto rise = [&](int x) {
            const double off = static_cast<double>(x - kHangarHalf) / (kHangarHalf + 1.2);
            return static_cast<int>(std::lround(2 * (10.0 + 8.0 * std::sqrt(std::max(0.0, 1 - off * off)))));
        };
        h.box(0, 0, back, right, 0, front, "smooth_stone");
        h.box(1, 0, back + 1, right - 1, 0, front - 1, h.mix({{"light_gray_concrete", 5}, {"smooth_stone", 1}}));
        const Mix wall = h.mix({{"light_gray_concrete", 1}});
        for (int z = back; z <= front; ++z) {
            for (int x = 0; x <= right; ++x) {
                const bool side = x == 0 || x == right, end = z == back;
                const int top = rise(x);
                if (side || end) {
                    for (int y = 1; y < top / 2; ++y) {
                        const bool rib = side ? z % 5 == 0 : x % 7 == 0;
                        const bool window = (y == 7 || y == 8) && !rib;
                        h.put(x, y, z, y == 1 ? h.id("polished_andesite") : rib ? h.id("white_concrete") : window ? h.id("light_blue_stained_glass") : y == 5 ? h.id(std::format("{}_concrete", paint)) : wall.main());
                    }
                }
                // Roof sheets with ribs, and beams under them.
                const bool rim = z == back || z == front;
                const std::string sheet = rim ? std::format("{}_concrete", paint) : "light_gray_concrete";
                h.put(x, top / 2, z, top % 2 == 0 ? std::string("smooth_stone_slab[type=bottom]") : sheet);
                if (top % 2 == 0) {
                    h.put(x, top / 2 - 1, z, sheet);
                }
                if (z % 5 == 0 && x > 0 && x < right) {
                    h.put(x, top / 2 - 2, z, "gray_concrete");
                    if (x % 9 == 5) {
                        h.put(x, top / 2 - 3, z, "sea_lantern");
                    }
                }
            }
        }
        // Side sheets close the steps in the curve near the walls.
        for (int z = back; z <= front; ++z) {
            for (const int x : {0, right}) {
                for (int y = rise(x) / 2; y < rise(x == 0 ? 1 : right - 1) / 2; ++y) {
                    h.put(x, y, z, z % 5 == 0 ? "white_concrete" : "light_gray_concrete");
                }
            }
        }
        // The front: a painted beam over the opening, with the doors pushed to both sides.
        for (int x = 0; x <= right; ++x) {
            for (int y = 16; y < rise(x) / 2; ++y) {
                h.put(x, y, front, "white_concrete");
            }
            if (x == 0 || x == right) {
                h.box(x, 1, front, x, rise(x) / 2 - 1, front, "white_concrete");
            }
        }
        for (const int x : {1, right - 1}) {
            h.box(x, 1, front, x, std::min(15, rise(x) / 2 - 1), front, std::format("{}_concrete", paint));
        }
        // A door for people at the back, and a workbench along each wall.
        h.clear(4, 1, back, 5, 2, back);
        h.box(3, 1, back, 3, 3, back, std::format("{}_concrete", paint));
        h.box(6, 1, back, 6, 3, back, std::format("{}_concrete", paint));
        static constexpr std::array kTools{"crafting_table", "smithing_table", "barrel[facing=up,open=false]", "anvil[facing=north]", "stonecutter[facing=west]", "blast_furnace[facing=west,lit=false]"};
        for (int z = 4; z < front - 3; z += 2) {
            h.put(right - 1, 1, z, kTools[static_cast<std::size_t>(z / 2) % kTools.size()]);
        }
        if (service) {
            const AircraftSize size = size_of(Aircraft::regional_jet);
            const Draft plane = h.part(kHangarHalf, 0, 2, Dir::south, Dir::west);
            build_aircraft(plane, Aircraft::regional_jet, fleet(9));
            h.stairs_up(kHangarHalf - size.door_z - 3, 0, 2 + size.door_x, Dir::east, size.floor, 1, "yellow_concrete", "yellow_concrete");
            h.put(kHangarHalf - size.door_z - 1, size.floor, 2 + size.door_x, "yellow_concrete");
            // Scaffolds round the tail, with a ladder up.
            for (const int x : {kHangarHalf - 9, kHangarHalf + 7}) {
                for (int z = 19; z <= 24; z += 5) {
                    h.box(x, 1, z, x, 5, z, "yellow_concrete");
                    h.box(x + 2, 1, z, x + 2, 5, z, "yellow_concrete");
                }
                h.box(x, 6, 19, x + 2, 6, 24, "spruce_planks");
                h.box(x, 3, 19, x + 2, 3, 19, "yellow_concrete");
                for (int y = 1; y <= 6; ++y) {
                    h.put(x + 1, y, 18, "ladder[facing=north,waterlogged=false]");
                    h.put_if_air(x + 1, y, 19, "yellow_concrete");
                }
                h.box(x, 7, 20, x, 7, 24, "iron_bars");
            }
            // One engine lies open on a trestle.
            const Draft engine = h.part(3, 0, 8, Dir::south, Dir::west);
            engine.box(0, 1, 0, 3, 1, 0, "spruce_planks");
            engine.box(0, 2, 0, 3, 2, 0, "light_gray_concrete");
            engine.put(4, 2, 0, "polished_deepslate");
            engine.put(-1, 2, 0, "gray_glazed_terracotta");
        } else {
            build_aircraft(h.part(8, 0, 12, Dir::south, Dir::west), Aircraft::propeller_low, fleet(10));
            build_aircraft(h.part(kHangarHalf + 6, 0, 6, Dir::south, Dir::west), Aircraft::propeller_high, fleet(12));
            for (int i = 0; i < 4; ++i) {
                h.put(2 + i, 1, 3, i % 2 == 0 ? "barrel[facing=up,open=false]" : "red_concrete");
            }
        }
    }

    void cargo_shed() {
        const Draft s = d_.part(kShedX, 0, kShedZ);
        constexpr int kRight = 31, kFront = 15;
        s.box(0, 0, 0, kRight, 0, kFront, "smooth_stone");
        for (int x = 0; x <= kRight; ++x) {
            for (int z = 0; z <= kFront; ++z) {
                if (x == 0 || x == kRight || z == 0 || z == kFront) {
                    const bool pillar = x % 8 == 0 || x == kRight || (z % 5 == 0 && (x == 0));
                    for (int y = 1; y <= 8; ++y) {
                        const bool gate = (z == 0 || z == kFront) && x % 8 >= 2 && x % 8 <= 6 && y <= 4 && x < kRight;
                        s.put(x, y, z, gate ? "air" : pillar ? "gray_concrete" : y == 1 ? "polished_andesite" : y == 6 ? "orange_concrete" : (y == 5 && !pillar) ? "gray_concrete" : y % 2 == 0 ? "light_gray_concrete" : "white_terracotta");
                    }
                }
                s.put(x, 9, z, x % 8 == 4 && z % 5 == 2 ? "light_blue_stained_glass" : "light_gray_concrete");
                if (x == 0 || x == kRight || z == 0 || z == kFront) {
                    s.put(x, 10, z, "smooth_stone_slab[type=bottom]");
                }
            }
        }
        for (const int z : {-1, kFront + 1}) {
            s.box(1, 5, z, kRight - 1, 5, z, "smooth_stone_slab[type=top]");
        }
        for (int x = 4; x < kRight; x += 8) {
            s.put(x, 8, 5, "sea_lantern");
            s.put(x, 8, 11, "sea_lantern");
        }
        // Pallets on shelves, with aisles between them.
        for (int x = 2; x < kRight - 1; x += 4) {
            for (int z = 5; z <= 10; ++z) {
                const std::uint64_t roll = hash_at(site_.seed, x, 4, z);
                for (int y = 1; y <= 5; ++y) {
                    s.put(x, y, z, y % 2 == 0 ? "spruce_slab[type=top]" : roll >> y & 1 ? (roll >> (y + 3) & 1 ? "barrel[facing=up,open=false]" : "stripped_oak_log[axis=y]") : "air");
                }
                if (z == 5 || z == 10) {
                    s.box(x, 1, z, x, 6, z, "orange_concrete");
                }
            }
        }
        // Lorries are being unloaded on the side of the road.
        lorry(d_.part(kShedX + 3, 0, kLaneTo + 3), "red", "white");
        lorry(d_.part(kShedX + 18, 0, kLaneTo + 3), "blue", "light_gray");
    }

    void fire_station() {
        const Draft f = d_.part(kFireX, 0, kFireZ);
        constexpr int kRight = 18, kFront = 13;
        f.box(0, 0, 0, kRight, 0, kFront, "polished_andesite");
        f.clear(0, 1, 0, kRight, 10, kFront);
        f.walls(0, 1, 0, kRight, 9, kFront, f.mix({{"bricks", 6}, {"granite", 1}}));
        f.walls(0, 1, 0, kRight, 1, kFront, "polished_andesite");
        f.walls(0, 5, 0, kRight, 5, kFront, "white_concrete");
        f.walls(-1, 10, -1, kRight + 1, 10, kFront + 1, "white_concrete");
        f.box(0, 10, 0, kRight, 10, kFront, "light_gray_concrete");
        f.box(1, 5, 1, kRight - 1, 5, kFront - 1, "smooth_stone");
        for (int bay = 0; bay < 3; ++bay) {
            const int x = 1 + bay * 6;
            f.clear(x, 1, kFront, x + 4, 4, kFront);
            f.box(x, 4, kFront, x + 4, 4, kFront, "red_concrete");
            f.box(x + 1, 7, kFront, x + 3, 8, kFront, "light_blue_stained_glass");
            f.box(x + 1, 6, kFront + 1, x + 3, 6, kFront + 1, "smooth_stone_slab[type=top]");
            f.box(x + 1, 7, 0, x + 3, 8, 0, "light_blue_stained_glass");
            f.box(x + 1, 2, 0, x + 3, 3, 0, "light_blue_stained_glass");
            f.put(x + 2, 5, 7, "sea_lantern");
        }
        for (const int x : {0, 6, 12, kRight}) {
            f.box(x, 1, kFront + 1, x, 9, kFront + 1, "white_concrete");
        }
        // Two engines ready to go.
        for (const int x : {2, 8}) {
            const Draft engine = f.part(x + 3, 0, kFront - 2, Dir::north, Dir::west);
            engine.box(0, 1, 0, 8, 1, 2, "red_concrete");
            for (const int wheel : {1, 4, 7}) {
                engine.put(wheel, 1, 0, "polished_blackstone");
                engine.put(wheel, 1, 2, "polished_blackstone");
            }
            engine.box(0, 2, 0, 1, 2, 2, "gray_stained_glass");
            engine.box(2, 2, 0, 8, 2, 2, "red_concrete");
            engine.box(2, 3, 0, 8, 3, 2, "white_concrete_slab[type=bottom]");
            engine.box(0, 3, 0, 1, 3, 2, "red_concrete_slab[type=bottom]");
            engine.put(1, 3, 1, "sea_lantern");
        }
        // The crew's room upstairs, with beds, a table and a stove.
        f.stairs_up(kRight - 1, 0, 2, Dir::south, 5, 1, "smooth_quartz", "smooth_quartz");
        for (int z = 3; z <= 6; ++z) {
            f.put(kRight - 2, 6, z, "iron_bars");
        }
        for (int x = 2; x <= 8; x += 3) {
            f.put(x, 6, 1, "red_bed[facing=north,occupied=false,part=head]");
            f.put(x, 6, 2, "red_bed[facing=north,occupied=false,part=foot]");
            f.put(x + 1, 6, 1, "barrel[facing=up,open=false]");
        }
        f.put(10, 6, 1, "smoker[facing=south,lit=false]");
        f.put(11, 6, 1, "smooth_quartz");
        f.put(12, 6, 1, "water_cauldron[level=3]");
        f.box(4, 6, 8, 7, 6, 8, "spruce_slab[type=top]");
        for (int x = 4; x <= 7; ++x) {
            f.put(x, 6, 7, "spruce_stairs[facing=north,half=bottom]");
            f.put(x, 6, 9, "spruce_stairs[facing=south,half=bottom]");
        }
        for (const int x : {4, 13}) {
            f.put(x, 10, 6, "sea_lantern");
        }
        // The tower where hoses hang to dry.
        f.walls(kRight - 3, 11, 0, kRight, 15, 3, "bricks");
        f.box(kRight - 3, 16, 0, kRight, 16, 3, "white_concrete_slab[type=bottom]");
        f.box(kRight - 2, 13, 3, kRight - 1, 14, 3, "gray_stained_glass");
    }

    void fuel_depot() {
        const Draft f = d_.part(kFuelX, 0, kFuelZ);
        f.box(0, 0, 0, 14, 0, 16, "smooth_stone");
        // A low wall would hold everything if a tank leaked; steps lead over it.
        f.walls(0, 1, 0, 14, 1, 12, "stone_bricks");
        f.put(7, 1, 13, "stone_brick_stairs[facing=north,half=bottom]");
        f.put(7, 1, 11, "stone_brick_stairs[facing=south,half=bottom]");
        for (const int cx : {3, 11}) {
            for (int a = -3; a <= 3; ++a) {
                for (int b = -3; b <= 3; ++b) {
                    const double away = std::hypot(a, b);
                    if (away > 3.3) {
                        continue;
                    }
                    for (int y = 1; y <= 8; ++y) {
                        if (away > 2.3 || y == 8) {
                            f.put(cx + a, y, 5 + b, y == 6 ? "orange_concrete" : "white_concrete");
                        }
                    }
                    f.put(cx + a, 9, 5 + b, away > 2.3 ? "iron_bars" : "smooth_stone_slab[type=bottom]");
                }
            }
            for (int y = 1; y <= 9; ++y) {
                f.put(cx, y, 9, "ladder[facing=south,waterlogged=false]");
            }
            f.put(cx, 9, 8, "smooth_stone_slab[type=bottom]");
            // A pipe to the pumps outside.
            for (int z = 9; z <= 13; ++z) {
                f.put(cx + 2, z == 12 ? 2 : 1, z, z == 12 ? "waxed_copper_block" : "waxed_cut_copper");
            }
            f.box(cx + 1, 1, 14, cx + 3, 2, 14, "orange_concrete");
            f.put(cx + 2, 2, 15, "polished_blackstone_button[face=wall,facing=south,powered=false]");
        }
        f.put(7, 1, 4, "red_concrete");
        f.put(7, 2, 4, "red_concrete_slab[type=bottom]");
    }

    void helicopter_pad() {
        const Draft p = d_.part(kPadX, 0, kPadZ);
        for (int a = -9; a <= 9; ++a) {
            for (int b = -9; b <= 9; ++b) {
                const double away = std::hypot(a, b);
                if (away < 9.4) {
                    p.put(a, 0, b, away > 8.4 ? "white_concrete" : away > 7.4 ? "red_concrete" : "gray_concrete");
                }
            }
        }
        p.write(-3, 0, -5, "H", "white_concrete", false, 2);
        for (const auto& [a, b] : {std::pair{0, 9}, {9, 0}, {-9, 0}, {0, -9}}) {
            p.put(a, 0, b, "verdant_froglight[axis=y]");
        }
        build_aircraft(p.part(-6, 0, 0), Aircraft::helicopter, fleet(site_.seed % 2 == 0 ? 1 : 4));
    }

    void green() {
        if (climate_ == Climate::dry) {
            return;
        }
        const BlockId grass = d_.id("short_grass"), block = d_.id("grass_block[snowy=false]");
        for (int z = 1; z < lie_.depth - 1; ++z) {
            for (int x = 1; x < end_; ++x) {
                if (d_.get(x, 0, z) == block && d_.empty(x, 1, z) && unit_at(site_.seed, x, 2, z) < 0.12) {
                    d_.put(x, 1, z, grass);
                }
            }
        }
    }

    World& w_;
    const Atlas& atlas_;
    const Site& site_;
    Lie lie_;
    Draft d_;
    Rng rng_;
    Climate climate_;
    int end_;
    int gate_x_ = 0;
};

}  // namespace

}  // namespace airsea

void build_airport(World& world, const Atlas& atlas, const Site& site) { airsea::Airport(world, atlas, site).build(); }
