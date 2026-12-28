// A seaport: land levelled and walled up from the sea bed, a dredged basin, a quay with cranes and a cargo ship, ferries,
// a yard full of containers with its railway, sheds, a customs house, a fishing harbour and a mole with a lighthouse.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <vector>

#include "country/airsea.hpp"
#include "country/airsea_kit.hpp"
#include "country/seaport_plan.hpp"
#include "country/vessels.hpp"

namespace airsea {

HarbourPlan plan_harbour(const Atlas& atlas, const Site& site) {
    // The sea lies where the outer part of the site is wettest, but rather not on the side of the road.
    constexpr int kProbe = 8;
    const auto wet = [&](Dir side) {
        int count = 0, all = 0;
        for (int z = site.z0; z <= site.z1; z += kProbe) {
            for (int x = site.x0; x <= site.x1; x += kProbe) {
                const double u = static_cast<double>(x - site.x0) / site.width(), v = static_cast<double>(z - site.z0) / site.depth();
                const double out = side == Dir::east ? u : side == Dir::west ? 1 - u : side == Dir::south ? v : 1 - v;
                if (out > 0.55) {
                    ++all;
                    count += atlas.ground(x + 0.5, z + 0.5) <= sea_level ? 1 : 0;
                }
            }
        }
        return static_cast<double>(count) / all - (side == site.front ? 0.35 : 0.0);
    };
    Dir sea = Dir::north;
    for (const Dir side : all_dirs) {
        sea = wet(side) > wet(sea) ? side : sea;
    }
    HarbourPlan plan{};
    Lie& lie = plan.lie;
    lie.across = sea;
    // The mole stands on the side that is more open to the sea.
    lie.along = wet(turn(sea, 1)) > wet(turn(sea, 3)) ? turn(sea, 1) : turn(sea, 3);
    const auto points = [&](Dir d) { return lie.along == d || lie.across == d; };
    lie.x = points(Dir::east) ? site.x0 : site.x1;
    lie.z = points(Dir::south) ? site.z0 : site.z1;
    const bool wide = sea == Dir::north || sea == Dir::south;
    lie.length = wide ? site.width() : site.depth();
    lie.depth = wide ? site.depth() : site.width();

    // The quay follows the natural shore as far as the ships' room allows.
    int dry = 0, all = 0;
    for (int z = 0; z < lie.depth; z += kProbe) {
        for (int x = 0; x < lie.length; x += kProbe) {
            ++all;
            dry += atlas.ground(lie.world_x(x, z), lie.world_z(x, z)) > sea_level ? 1 : 0;
        }
    }
    const int natural = lie.depth * dry / all;
    plan.quay = lie.depth > 150 ? std::clamp(natural, 78, 98) : std::clamp(natural, 52, 60);
    plan.longer = lie.length > 150;
    plan.ship_x = plan.longer ? 6 : 4;
    plan.free_ferry_x = plan.longer ? 118 : 87;
    plan.ferry_x = plan.longer ? 136 : -1;
    plan.jetty_wide = plan.longer;
    plan.customs_x = plan.longer ? 140 : 95;
    plan.customs_z = plan.longer ? 18 : 38;
    plan.boats_x = plan.longer ? 157 : 104;

    const double road_x = (site.road_x - lie.x) * dx(lie.along) + (site.road_z - lie.z) * dz(lie.along);
    if (site.front == opposite(sea)) {
        plan.gate = Dir::north;
        plan.gate_at = std::clamp(static_cast<int>(road_x), 16, lie.length - 17);
    } else {
        const bool east = site.front == lie.along;
        plan.gate = east ? Dir::east : Dir::west;  // the mole's side only if the road is there
        plan.gate_at = 12;
    }
    return plan;
}

namespace {

constexpr int kRoadFrom = 9, kRoadTo = 15;
constexpr int kSeaBed = -11;      // the basin is dredged at least this deep
constexpr int kApronDepth = 18;   // the strip along the quay that belongs to cranes and trains

class Seaport {
public:
    Seaport(World& world, const Atlas& atlas, const Site& site)
        : w_(world), atlas_(atlas), site_(site), plan_(plan_harbour(atlas, site)), d_(draft_of(world, site, plan_.lie)), rng_(site.seed),
          climate_(atlas.climate((site.x0 + site.x1) / 2.0, (site.z0 + site.z1) / 2.0)), length_(plan_.lie.length), depth_(plan_.lie.depth), quay_(plan_.quay) {}

    void build() {
        earthworks();
        quay_edge();
        mole();
        roads();
        const int ship_end = plan_.ship_x + cargo_size().length;
        railway(8, ship_end + 2);
        yard(8, ship_end);
        for (int x = plan_.ship_x + kFirstCrane; x < ship_end - 34; x += 24) {
            gantry_crane(x);
        }
        cargo_ship();
        ferries();
        ferry_hall(ship_end + 4, 19, plan_.longer ? 24 : 20);
        customs_house(plan_.customs_x, plan_.customs_z);
        fishing_harbour();
        lamps();
        const bool side = plan_.gate != Dir::north;
        const int x = !side ? plan_.gate_at : plan_.gate == Dir::west ? 0 : length_ - 1, z = side ? plan_.gate_at : 0;
        lay_drive(w_, atlas_, site_, d_.wx(x, z), d_.wz(x, z), d_.turned(plan_.gate), 3.5);
    }

private:
    VesselSize cargo_size() const { return size_of(Vessel::container_ship, plan_.longer); }

    // The highest solid block of the untouched land or sea bed, counted from the quay.
    int natural_top(int x, int z) const {
        int y = 120;
        while (y > -30 && (d_.empty(x, y, z) || d_.get(x, y, z) == water_ || d_.get(x, y, z) == ice_)) {
            --y;
        }
        return y;
    }

    bool in_gateway(int x, int z) const {
        switch (plan_.gate) {
            case Dir::north: return z <= kRoadFrom && std::abs(x - plan_.gate_at) < 6;
            case Dir::west: return x <= kBank + 1 && std::abs(z - plan_.gate_at) < 6;
            default: return x >= length_ - kBank - 2 && std::abs(z - plan_.gate_at) < 6;
        }
    }

    void earthworks() {
        const Mix fill = d_.mix({{"stone", 4}, {"andesite", 2}, {"cobblestone", 1}});
        const Mix wall = d_.mix({{"stone_bricks", 5}, {"polished_andesite", 1}, {"cracked_stone_bricks", 1}});
        const Mix wet_wall = d_.mix({{"mossy_stone_bricks", 3}, {"stone_bricks", 2}, {"prismarine_bricks", 1}});
        const Mix paving = d_.mix({{"smooth_stone", 5}, {"light_gray_concrete", 2}, {"andesite", 1}});
        const Mix bed = d_.mix({{"sand", 4}, {"gravel", 2}, {"clay", 1}});
        const Mix rock = d_.mix({{"stone", 3}, {"andesite", 2}, {"mossy_cobblestone", 1}, {"cobblestone", 2}});
        const Mix grass = turf(w_, climate_);
        for (int z = 0; z < depth_; ++z) {
            for (int x = 0; x < length_; ++x) {
                const int old = natural_top(x, z);
                const int to_side = std::min(x, length_ - 1 - x);
                if (z <= quay_) {
                    const int away = std::min(to_side, z);
                    const int bank = in_gateway(x, z) ? 0 : std::max(0, kBank - away);
                    const int top = std::clamp(old, 0, bank);
                    const bool edge = away == 0 || z == quay_;
                    for (int y = old; y < 0; ++y) {
                        d_.put(x, y, z, edge ? (y <= kWater + 1 ? wet_wall : wall) : fill);
                    }
                    for (int y = top + 1; y <= std::max(old, 3); ++y) {
                        d_.put(x, y, z, air);
                    }
                    if (top > 0) {
                        d_.put(x, top, z, away > 1 && bank - top > 0 ? rock : grass);
                        d_.put(x, 0, z, fill);
                    } else {
                        d_.put(x, 0, z, away < kBank && old > 0 ? grass : paving);
                    }
                    continue;
                }
                // The basin. Near its sides the old shore stays, as a slope of rock.
                const int away = std::min(to_side, depth_ - 1 - z);
                const int highest = kSeaBed + static_cast<int>(std::max(0, 8 - away) * 1.6);
                const int top = std::min(old, highest);
                for (int y = top + 1; y <= std::max(old, kWater); ++y) {
                    d_.put(x, y, z, y <= kWater ? water_ : air);
                }
                if (top < old) {
                    d_.put(x, top - 1, z, fill);
                    d_.put(x, top, z, away < 8 ? rock : bed);
                }
            }
        }
    }

    void quay_edge() {
        const int last = length_ - kMoleWidth - 1;
        for (int x = 0; x <= last; ++x) {
            d_.put(x, 0, quay_, x % 6 < 3 ? "yellow_concrete" : "polished_andesite");
            d_.put(x, 0, quay_ - 1, "polished_andesite");
            // Pillars of the wall go down to the sea bed; between them hang ladders and fenders.
            const bool gap = std::abs(x - plan_.free_ferry_x) < 8 || (plan_.ferry_x > 0 && std::abs(x - plan_.ferry_x) < 8);
            if (x % 8 == 4 && !gap) {
                d_.put(x, 1, quay_, "polished_blackstone");
                for (int y = -5; y <= -1; ++y) {
                    d_.put(x, y, quay_ + 1, "black_concrete");
                }
            }
            if (x % 24 == 12 && !gap) {
                for (int y = kWater - 1; y <= 0; ++y) {
                    d_.put(x, y, quay_ + 1, y < kWater + 1 ? "ladder[facing=south,waterlogged=true]" : "ladder[facing=south,waterlogged=false]");
                }
            }
        }
    }

    // A dam of rough blocks with a paved top and a parapet towards the sea; it ends in a short arm with a lighthouse.
    void mole() {
        const Mix rubble = d_.mix({{"andesite", 3}, {"stone", 2}, {"cobblestone", 3}, {"mossy_cobblestone", 2}, {"tuff", 1}});
        const Mix top = d_.mix({{"stone_bricks", 4}, {"polished_andesite", 2}, {"smooth_stone", 1}});
        const int middle = length_ - 5, far = depth_ - 7, tip = length_ - 20;
        const auto distance = [&](int x, int z) {
            const double stem = z <= far ? std::abs(x - middle) : std::hypot(x - middle, z - far);
            const double arm = x >= tip ? std::abs(z - far) : std::hypot(x - tip, z - far) - 2.4;
            return std::min(stem, arm);
        };
        for (int z = quay_ + 1; z < depth_; ++z) {
            for (int x = tip - 14; x < length_; ++x) {
                const double out = distance(x, z) - 3.4, rough = 1.6 * noise2(site_.seed, x / 2.5, z / 2.5);
                const int height = out <= 0 ? 0 : static_cast<int>(std::floor(0.4 - (out + rough) * 0.95));
                if (height < kSeaBed) {
                    continue;
                }
                for (int y = natural_top(x, z) + 1; y < height; ++y) {
                    d_.put(x, y, z, rubble);
                }
                d_.put(x, height, z, out <= 0 ? top : rubble);
                const bool sea_side = out <= 0 && ((x > middle + 2 && z < far + 2) || z > far + 2);
                if (sea_side && std::hypot(x - tip, z - far) > 6) {
                    d_.put(x, 1, z, "stone_bricks");
                    d_.put(x, 2, z, "stone_brick_slab[type=bottom]");
                }
            }
        }
        for (int z = quay_ + 8; z < far - 4; z += 14) {
            street_lamp(d_.part(middle + 2, 0, z), Dir::west);
        }
        lighthouse(d_.part(tip, 0, far, Dir::south, Dir::west));  // its door faces along the arm
    }

    void lighthouse(const Draft& t) const {
        constexpr int kTop = kLighthouseTop;
        const std::string_view stripe = site_.seed % 3 == 0 ? "black_concrete" : "red_concrete";
        const auto disc = [&](int y, double radius, std::string_view block, double hollow = -1) {
            for (int a = -7; a <= 7; ++a) {
                for (int b = -7; b <= 7; ++b) {
                    if (const double away = std::hypot(a, b); away <= radius && away > hollow) {
                        t.put(a, y, b, block);
                    }
                }
            }
        };
        disc(0, 5.4, "polished_andesite");
        for (int y = 1; y < kTop; ++y) {
            const double radius = y < 3 ? 5.2 : 4.3;
            disc(y, radius, y < 3 ? "stone_bricks" : (y - 3) / 5 % 2 == 1 ? stripe : "white_concrete", 2.9);
        }
        for (int y = 7; y < kTop - 2; y += 5) {
            t.put(0, y, -4, "gray_stained_glass");
            t.put(0, y, 4, "gray_stained_glass");
        }
        disc(kTop - 1, 5.2, "stone_brick_slab[type=top]", 4.3);
        disc(kTop, 6.2, "stone_bricks");
        winding_stairs(t, kTop, "stone_bricks", "stone_bricks", "stone_brick");
        disc(kTop + 1, 6.3, "iron_bars", 5.4);
        // The lamp in its glass, under a pointed roof on four posts.
        t.box(-1, kTop + 1, -1, 1, kTop + 4, 1, "glass");
        t.box(0, kTop + 1, 0, 0, kTop + 4, 0, "sea_lantern");
        for (const int a : {-3, 3}) {
            for (const int b : {-3, 3}) {
                t.box(a, kTop + 1, b, a, kTop + 4, b, "polished_deepslate_wall");
            }
        }
        for (int k = 0; k < 5; ++k) {
            disc(kTop + 5 + k, 5.0 - k * 1.1, stripe);
        }
        t.put(0, kTop + 10, 0, "waxed_lightning_rod[facing=up]");
        t.clear(-2, 1, -5, -2, 2, -3);
    }

    void roads() {
        const Mix asphalt = d_.mix({{"polished_deepslate", 4}, {"gray_concrete", 3}, {"deepslate_tiles", 1}});
        const BlockId white = d_.id("white_concrete");
        const auto lane = [&](int x0, int z0, int x1, int z1) { d_.box(x0, 0, z0, x1, 0, z1, asphalt); };
        const int from = plan_.gate == Dir::west ? 0 : kBank + 1, to = plan_.gate == Dir::east ? length_ - 1 : length_ - kBank - 2;
        lane(from, kRoadFrom, to, kRoadTo);
        for (int x = from + 1; x + 2 <= to; x += 7) {
            d_.box(x, 0, (kRoadFrom + kRoadTo) / 2, x + 2, 0, (kRoadFrom + kRoadTo) / 2, Mix(white));
        }
        if (plan_.gate == Dir::north) {
            lane(plan_.gate_at - 3, 0, plan_.gate_at + 3, kRoadFrom);
        }
        // Down to the ferries, with lanes to queue in.
        const int first = plan_.free_ferry_x - 6, last = (plan_.ferry_x > 0 ? plan_.ferry_x : plan_.free_ferry_x) + 6;
        lane(first, 34, last, quay_ - 2);
        for (int x = first; x <= last + 1; x += 4) {
            for (int z = 38; z < quay_ - 6; ++z) {
                if (z % 5 < 3) {
                    d_.put(x, 0, z, white);
                }
            }
            if (x <= last - 3) {
                for (int z = 37; z + 5 < quay_ - 8; z += 7) {
                    if (rng_.chance(0.35)) {
                        // Noses towards the ships.
                        car(d_.part(x + 1, 0, z + 4, Dir::north, Dir::east), rng_.bits());
                    }
                }
            }
        }
        d_.box(first, 0, quay_ - 5, last, 0, quay_ - 5, Mix(white));
        // From the road to the queue, past the ferry hall.
        const int join = plan_.longer ? 134 : 109;
        lane(join - 2, kRoadTo + 1, join + 2, 36);
        lane(std::min(join - 2, last), 34, join + 2, 37);
    }

    // Two tracks sunk into the quay, with a train of flat wagons.
    void railway(int from, int to) {
        const int first = quay_ - 11;
        const BlockId steel = d_.id("polished_deepslate"), sleeper = d_.id("spruce_planks"), bed = d_.id("andesite");
        for (const int z0 : {first, first + 5}) {
            for (int x = from; x <= to; ++x) {
                for (int z = z0; z < z0 + 3; ++z) {
                    d_.put(x, 0, z, z != z0 + 1 ? steel : x % 3 == 0 ? sleeper : bed);
                }
            }
            for (int z = z0; z < z0 + 3; ++z) {
                d_.put(to + 1, 1, z, z == z0 + 1 ? "red_concrete" : "polished_andesite");
            }
        }
        const Draft train = d_.part(from + 4, 0, first);
        // A small diesel engine, then wagons.
        train.box(0, 1, 0, 9, 1, 2, "gray_concrete");
        train.box(0, 2, 0, 9, 3, 2, "orange_concrete");
        train.box(6, 2, 0, 8, 4, 2, "orange_concrete");
        train.box(6, 4, 0, 8, 4, 2, "gray_stained_glass");
        train.box(6, 5, 0, 8, 5, 2, "gray_concrete_slab[type=bottom]");
        train.box(0, 2, 0, 0, 2, 2, "yellow_concrete");
        train.put(3, 4, 1, "polished_blackstone_wall");
        for (int x = 11, k = 0; x + 13 < to - from - 6; x += 15, ++k) {
            train.box(x, 1, 0, x + 13, 1, 2, "gray_concrete");
            train.put(x - 1, 1, 1, "iron_chain[axis=x]");
            for (const int wheel : {1, 3, 10, 12}) {
                train.put(x + wheel, 1, 0, "polished_blackstone");
                train.put(x + wheel, 1, 2, "polished_blackstone");
            }
            if (k != 2) {
                container(train.part(x + 1, 1, 0), 12, hash_at(site_.seed, k, 7, 0));
            }
        }
    }

    void yard(int from, int to) {
        const int first = kRoadTo + 3, last = quay_ - kApronDepth - 1;
        const bool two_rows = last - first >= 34;
        if (two_rows) {
            shed(from + 2, first, 34, 14, "red_concrete");
            shed(from + 42, first, std::min(34, to - from - 44), 14, "blue_concrete");
        } else {
            shed(to - 36, first, 34, std::min(16, last - first - 3), "red_concrete");
        }
        const int stack_from = two_rows ? first + 19 : first, stack_to_x = two_rows ? to : to - 40;
        // Blocks of containers in rows of three, with lanes for the lifting frame and for lorries.
        int block = 0;
        for (int z = stack_from; z + 9 <= last; z += 15) {
            for (int x = from; x + 12 <= stack_to_x; x += 14, ++block) {
                for (int row = 0; row < 3; ++row) {
                    const int high = static_cast<int>(hash_at(site_.seed, block, row, 3) % 4);
                    for (int k = 0; k < high; ++k) {
                        const std::uint64_t paint = hash_at(site_.seed, block * 4 + row, k, 4);
                        const bool two = paint / 32 % 3 == 0;
                        container(d_.part(x, k * 3, z + row * 3), two ? 6 : 12, paint);
                        if (two) {
                            container(d_.part(x + 6, k * 3, z + row * 3), 6, paint / 64);
                        }
                    }
                }
                d_.box(x, 0, z - 1, x + 11, 0, z - 1, "yellow_concrete");
            }
            if (z == stack_from) {
                lifting_frame(d_.part(from + 20, 0, z - 2), 14);
            }
        }
        // An open container shows what is inside; a lorry waits for its load.
        container(d_.part(stack_to_x - 8, 0, last - 3, Dir::west, Dir::north), 6, 2, true);
        lorry(d_.part(stack_to_x - 30, 0, stack_from + 11), "blue", "orange");
    }

    // A frame on wheels that straddles a block of containers.
    void lifting_frame(const Draft& at, int width) const {
        for (const int x : {0, 7}) {
            for (const int z : {0, width - 2}) {
                at.box(x, 2, z, x, 14, z, "yellow_concrete");
                at.put(x, 1, z, "polished_blackstone");
            }
            at.box(x, 14, 0, x, 14, width - 2, "yellow_concrete");
        }
        for (const int z : {0, width - 2}) {
            at.box(0, 2, z, 7, 2, z, "yellow_concrete");
            at.box(0, 14, z, 7, 14, z, "yellow_concrete");
        }
        at.box(1, 15, 4, 6, 16, 6, "light_gray_concrete");
        at.box(2, 12, 4, 5, 13, 6, "iron_chain[axis=y]");
        at.clear(3, 12, 4, 4, 13, 6);
        at.box(2, 11, 4, 5, 11, 6, "gray_concrete");
        at.box(1, 12, width - 4, 3, 13, width - 3, "gray_stained_glass");
    }

    // A crane that spans the tracks and reaches out over the ship.
    void gantry_crane(int x) {
        const Draft c = d_.part(x, 0, quay_);
        static constexpr std::array kPaints{"red_concrete", "blue_concrete", "white_concrete", "light_blue_concrete"};
        const std::string_view paint = kPaints[static_cast<std::size_t>(site_.seed / 4 % kPaints.size())];
        constexpr int kBack = -15, kFront = -2, kReach = 23, kTail = -26, kPeak = 39;
        for (const int side : {-5, 5}) {
            for (const int z : {kBack, kFront}) {
                c.box(side, 2, z, side, kCraneBeam, z, paint);
                c.box(side - 1, 1, z, side + 1, 1, z, "polished_blackstone");
                c.box(side - 1, 2, z, side + 1, 2, z, paint);
            }
            // Beams between the legs, and a brace across each side.
            c.box(side, 11, kBack, side, 11, kFront, paint);
            for (int i = 1; i < kFront - kBack; ++i) {
                c.put(side, 11 + i + (i > 6 ? 1 : 0), kBack + i, paint);
            }
        }
        for (const int z : {kBack, kFront}) {
            c.box(-5, 11, z, 5, 11, z, paint);
            c.box(-5, kCraneBeam, z, 5, kCraneBeam, z, paint);
        }
        // The boom: two girders with ties, a walkway along one side.
        for (int z = kTail; z <= kReach; ++z) {
            c.put(-2, kCraneBeam + 1, z, paint);
            c.put(2, kCraneBeam + 1, z, paint);
            if (z % 5 == 0) {
                c.box(-1, kCraneBeam + 1, z, 1, kCraneBeam + 1, z, paint);
            }
            c.put(-3, kCraneBeam + 1, z, "smooth_stone_slab[type=top]");
            c.put(-4, kCraneBeam + 1, z, "smooth_stone_slab[type=top]");
            c.put(-5, kCraneBeam + 2, z, "iron_bars");
            c.put(-5, kCraneBeam + 1, z, "smooth_stone_slab[type=top]");
        }
        c.box(-2, kCraneBeam + 1, kReach, 2, kCraneBeam + 1, kReach, paint);
        c.put(0, kCraneBeam + 1, kReach, "redstone_block");
        // The mast over the front legs, and stays from its top to both ends of the boom.
        for (const int side : {-2, 2}) {
            c.box(side, kCraneBeam + 2, kFront, side, kPeak, kFront, paint);
            for (const int end : {kReach - 2, kTail + 3}) {
                const int run = std::abs(end - kFront), fall = kPeak - kCraneBeam - 2;
                for (int i = 1; i < run; ++i) {
                    const int z = kFront + (end > kFront ? i : -i);
                    c.put(side, kPeak - fall * i / run, z, "light_gray_concrete_slab[type=bottom]");
                    if (fall * i / run != fall * (i - 1) / run) {
                        c.put(side, kPeak - fall * i / run, z, "light_gray_concrete");
                    }
                }
            }
        }
        c.box(-2, kPeak, kFront, 2, kPeak, kFront, paint);
        // The winch house behind, and the trolley with its cabin and a container on the hook.
        c.box(-1, kCraneBeam + 2, kTail + 1, 1, kCraneBeam + 5, kTail + 8, "light_gray_concrete");
        c.box(-1, kCraneBeam + 6, kTail + 1, 1, kCraneBeam + 6, kTail + 8, "smooth_stone_slab[type=bottom]");
        const int trolley = 3 + static_cast<int>(hash_at(site_.seed, x, 0, 0) % 9);
        c.box(-1, kCraneBeam + 1, trolley, 1, kCraneBeam + 1, trolley + 3, "gray_concrete");
        c.box(-1, kCraneBeam - 2, trolley + 4, 1, kCraneBeam, trolley + 5, "gray_stained_glass");
        c.box(-1, kCraneBeam + 1, trolley + 4, 1, kCraneBeam + 1, trolley + 5, "white_concrete");
        const int hook = 20;
        for (const int side : {-1, 1}) {
            for (const int z : {trolley, trolley + 2}) {
                c.box(side, hook + 1, z, side, kCraneBeam, z, "iron_chain[axis=y]");
            }
        }
        c.box(-2, hook, trolley, 2, hook, trolley + 2, "yellow_concrete");
        container(c.part(-6, hook - 4, trolley), 12, hash_at(site_.seed, x, 1, 0));
        // A ladder up the rear leg to the walkway.
        for (int y = 1; y <= kCraneBeam + 1; ++y) {
            c.put(-5, y, kBack - 1, "ladder[facing=north,waterlogged=false]");
        }
        c.put(-5, kCraneBeam + 2, kBack - 1, air);
        c.put(-5, kCraneBeam + 2, kBack, "iron_bars");
    }

    void cargo_ship() {
        const VesselSize size = cargo_size();
        const int middle = quay_ + 2 + size.half_beam;
        const Vessel kind = site_.seed / 128 % 3 == 0 ? Vessel::bulk_carrier : Vessel::container_ship;
        build_vessel(d_.part(plan_.ship_x, kWater, middle), kind, site_.seed / 256, plan_.longer);
        // The gangway: three steps up beside the ship to an opening in its bulwark, next to the crew's door.
        const int x = plan_.ship_x + size.length - static_cast<int>(size.length * 0.27) + 2, z = quay_ + 1, deck = size.deck + kWater;
        d_.stairs_up(x - deck, 0, z, Dir::east, deck, 1, "smooth_quartz", "air");
        for (int i = 0; i < deck; ++i) {
            d_.put(x - deck + i, i, z, "smooth_quartz_slab[type=top]");
        }
        d_.put(x, deck, z, "smooth_quartz");
        d_.clear(x, deck + 1, z, x, deck + 3, z + 1);
        d_.put(x + 1, deck + 1, z, "iron_bars");
        // Mooring lines from the bow and the stern.
        for (const int from : {plan_.ship_x + 14, plan_.ship_x + size.length - 5}) {
            d_.put(from, 1, quay_, "polished_blackstone");
            d_.put(from, 1, quay_ + 1, "iron_chain[axis=z]");
        }
    }

    void ferries() {
        const VesselSize size = size_of(Vessel::ferry);
        for (const int x : {plan_.free_ferry_x, plan_.ferry_x}) {
            if (x < 0) {
                continue;
            }
            // A frame with the berth's number carries the ramp's cables.
            const int number = x == plan_.free_ferry_x ? 1 : 2;
            for (const int side : {-7, 7}) {
                d_.box(x + side, 1, quay_ - 1, x + side, 8, quay_ - 1, "light_gray_concrete");
                d_.put(x + side, 9, quay_ - 1, "sea_lantern");
            }
            d_.box(x - 7, 7, quay_ - 1, x + 7, 8, quay_ - 1, "blue_concrete");
            d_.part(x + 1, 0, quay_ - 1, Dir::west, Dir::north).write(0, 9, 0, std::to_string(number), "yellow_concrete", true);
            for (int i = -5; i <= 5; ++i) {
                d_.put(x + i, 0, quay_ - 1, i % 2 == 0 ? "yellow_concrete" : "black_concrete");
                d_.put(x + i, 0, quay_, "light_gray_concrete");
            }
            if (x == plan_.ferry_x) {
                build_vessel(d_.part(x, kWater, quay_ + 1 + size.length, Dir::north, Dir::east), Vessel::ferry, site_.seed / 512);
                d_.box(x - 5, 0, quay_ + 1, x + 5, 0, quay_ + 1, "light_gray_concrete");
            }
        }
    }

    // A long shed with a pitched roof and wide gates on both long sides, filled with goods.
    void shed(int x0, int z0, int width, int depth, std::string_view colour) {
        const Draft s = d_.part(x0, 0, z0);
        const int right = width - 1, front = depth - 1, eaves = 7;
        const Mix brick = s.mix({{"bricks", 7}, {"granite", 1}, {"brown_terracotta", 1}});
        const BlockId pier = s.id("stone_bricks"), glass = s.id("gray_stained_glass"), frame = s.id("dark_oak_log[axis=y]");
        const auto roof = [&](int z) { return eaves + 1 + (std::min(z, front - z) + 1) / 2; };
        s.box(0, 0, 0, right, 0, front, "polished_andesite");
        for (int x = 0; x <= right; ++x) {
            for (int z = 0; z <= front; ++z) {
                const bool end = x == 0 || x == right, side = z == 0 || z == front;
                if (end || side) {
                    const int along = side ? x : z;
                    const bool pillar = along % 6 == 0 || (end && side) || x == right;
                    const int top = side ? eaves : roof(z) - 1;
                    for (int y = 1; y <= top; ++y) {
                        const bool gate = side && along % 12 >= 7 && along % 12 <= 11 && y <= 4 && x < right;
                        const bool window = !gate && !pillar && (y == 5 || y == 6) && along % 6 >= 2 && along % 6 <= 4;
                        s.put(x, y, z, gate ? air : pillar || y == 1 ? pier : window ? glass : brick.at(x, y, z));
                    }
                }
                s.put(x, roof(z), z, (std::min(z, front - z) + 1) % 2 == 0 ? "deepslate_tile_slab[type=bottom]" : "deepslate_tile_slab[type=top]");
                if (x % 6 == 0 && !side && !end) {
                    s.put(x, eaves, z, "dark_oak_log[axis=z]");
                }
            }
            // Eaves over the gates, in the shed's colour.
            for (const int z : {-1, front + 1}) {
                s.put(x, eaves + 1, z, "deepslate_tile_slab[type=bottom]");
                if (x % 12 >= 6 && x < right) {
                    s.put(x, 5, z, x % 12 == 6 ? std::string("stone_brick_slab[type=top]") : std::format("{}_slab[type=top]", colour));
                }
            }
        }
        for (const int x : {-1, width}) {
            for (int z = -1; z <= front + 1; ++z) {
                s.put(x, roof(std::clamp(z, 0, front)), z, colour);
            }
        }
        for (int x = 3; x < right; x += 6) {
            s.put(x, eaves, depth / 2, "sea_lantern");
            s.put_if_air(x, eaves + 1, depth / 2, "iron_chain[axis=y]");
        }
        for (int x = 6; x < right - 2; x += 12) {
            s.box(x, 1, depth / 2, x, eaves, depth / 2, Mix(frame));
        }
        // Sacks, barrels, bales and planks between the gates.
        static constexpr std::array kGoods{"barrel[facing=up,open=false]", "hay_block[axis=y]", "stripped_oak_log[axis=x]", "white_wool", "spruce_planks", "melon"};
        for (int x = 1; x < right; ++x) {
            if (x % 12 >= 6) {
                continue;  // the way through from gate to gate
            }
            for (int z = 2; z < front - 1; ++z) {
                const std::uint64_t pile = hash_at(site_.seed, x0 + x / 3, 8, z / 3);
                if (x % 3 == 0 || z % 3 == 0 || pile % 4 == 0) {
                    continue;
                }
                const int high = 1 + static_cast<int>(pile / 4 % 3);
                for (int y = 1; y <= high; ++y) {
                    s.put(x, y, z, kGoods[static_cast<std::size_t>(pile / 16 % kGoods.size())]);
                }
            }
        }
    }

    // Glass and white frames; inside are ticket desks, seats and a cafe.
    void ferry_hall(int x0, int z0, int width) {
        const Draft h = d_.part(x0, 0, z0);
        const int right = width - 1, front = 12, roof = 6;
        h.box(0, 0, 0, right, 0, front, "polished_diorite");
        for (int x = 0; x <= right; ++x) {
            for (int z = 0; z <= front; ++z) {
                const bool end = x == 0 || x == right, side = z == 0 || z == front;
                if (end || side) {
                    const bool pillar = (side ? x : z) % 4 == 0 || (end && side);
                    for (int y = 1; y < roof; ++y) {
                        h.put(x, y, z, pillar ? "white_concrete" : y == 1 ? "polished_andesite" : y == roof - 1 ? "light_blue_concrete" : "light_blue_stained_glass");
                    }
                }
                h.put(x, roof, z, x % 6 == 3 && z % 5 == 3 ? "sea_lantern" : "white_concrete");
            }
        }
        for (int x = -2; x <= right + 2; ++x) {
            for (int z = -2; z <= front + 2; ++z) {
                const bool rim = x == -2 || x == right + 2 || z == -2 || z == front + 2;
                h.put_if_air(x, roof, z, "white_concrete");
                h.put(x, roof + 1, z, rim ? "blue_concrete_slab[type=bottom]" : "smooth_stone_slab[type=bottom]");
            }
        }
        for (const int z : {0, front}) {
            const int x = z == 0 ? 5 : width - 7;
            h.box(x - 1, 1, z, x + 2, 4, z, "blue_concrete");
            h.clear(x, 1, z, x + 1, 3, z);
        }
        for (int x = 10; x < right - 2; x += 3) {
            h.put(x, 1, 3, "smooth_quartz");
            h.put(x + 1, 1, 3, "smooth_quartz");
            h.put(x, 2, 3, "light_blue_stained_glass_pane");
            h.put(x + 2, 1, 3, "blue_concrete");
            h.put(x, 3, 0, "black_concrete");
        }
        for (int x = 3; x + 3 < width - 8; x += 5) {
            h.box(x, 1, 8, x + 3, 1, 8, "blue_wool_stairs[facing=south,half=bottom]");
            h.box(x, 1, 9, x + 3, 1, 9, "blue_wool_stairs[facing=north,half=bottom]");
        }
        h.put(right - 1, 1, 6, "smoker[facing=west,lit=false]");
        h.put(right - 1, 1, 7, "barrel[facing=up,open=false]");
        h.put(1, 1, front - 1, "potted_fern");
        h.put(right - 1, 1, front - 1, "potted_fern");
        bus(beside_kerb(d_.part(x0 + 9, 0, kRoadTo - 2), 11), "light_blue");
    }

    // Three storeys of brick with stone corners, a clock over the door and a steep roof.
    void customs_house(int x0, int z0) {
        const Draft h = d_.part(x0, 0, z0);
        constexpr int kRight = 14, kFront = 10, kFloors = 3, kStorey = 5;
        const Mix brick = h.mix({{"bricks", 8}, {"granite", 1}});
        const int top = kFloors * kStorey;
        h.box(0, 0, 0, kRight, 0, kFront, "polished_andesite");
        h.clear(0, 1, 0, kRight, top + 9, kFront);
        for (int y = 1; y <= top; ++y) {
            h.walls(0, y, 0, kRight, y, kFront, y == 1 ? h.mix({{"stone_bricks", 1}}) : brick);
            if (y % kStorey == 0) {
                h.box(1, y, 1, kRight - 1, y, kFront - 1, "spruce_planks");
                h.walls(-1, y, -1, kRight + 1, y, kFront + 1, "smooth_stone_slab[type=top]");
            }
            for (const int x : {0, kRight}) {
                for (const int z : {0, kFront}) {
                    h.put(x, y, z, "stone_bricks");
                }
            }
        }
        for (int floor = 0; floor < kFloors; ++floor) {
            const int y = floor * kStorey + 2;
            for (int x = 2; x < kRight; x += 3) {
                for (const int z : {0, kFront}) {
                    h.box(x, y, z, x, y + 1, z, "light_blue_stained_glass_pane");
                    h.put(x, y + 2, z, "chiseled_stone_bricks");
                    h.put(x, y - 1, z == 0 ? -1 : kFront + 1, "stone_brick_slab[type=top]");
                }
            }
            for (int z = 2; z < kFront; z += 3) {
                for (const int x : {0, kRight}) {
                    h.box(x, y, z, x, y + 1, z, "light_blue_stained_glass_pane");
                    h.put(x, y + 2, z, "chiseled_stone_bricks");
                }
            }
            h.put(5, floor * kStorey + kStorey, 5, "sea_lantern");
        }
        // The door, at the side of the road, under a clock.
        h.box(6, 1, 0, 8, 4, 0, "stone_bricks");
        h.clear(7, 1, 0, 7, 2, 0);
        h.door(7, 1, 0, "dark_oak_door", Dir::south);
        h.put(7, 0, -1, "polished_andesite");
        h.clear(6, 1, -1, 8, 3, -1);
        h.box(6, 11, -1, 8, 13, -1, "white_concrete");
        h.put(7, 12, -1, "polished_deepslate");
        h.box(6, 14, -1, 8, 14, -1, "stone_brick_slab[type=bottom]");
        h.stairs_up(kRight - 1, 0, 2, Dir::south, kStorey, 1, "spruce", "spruce_planks");
        h.stairs_up(kRight - 2, kStorey, 6, Dir::north, kStorey, 1, "spruce", "spruce_planks");
        // A counter for papers, offices above.
        h.box(1, 1, 6, 9, 1, 6, "dark_oak_planks");
        h.clear(5, 1, 6, 5, 1, 6);
        h.put(3, 2, 6, "lantern[hanging=false,waterlogged=false]");
        for (int x = 1; x < 9; x += 2) {
            h.put(x, 1, kFront - 1, "barrel[facing=north,open=false]");
            h.put(x, 2, kFront - 1, "chiseled_bookshelf[facing=north]");
        }
        for (int floor = 1; floor < kFloors; ++floor) {
            const int y = floor * kStorey + 1;
            for (int x = 2; x < 9; x += 4) {
                h.put(x, y, 3, "dark_oak_slab[type=top]");
                h.put(x + 1, y, 3, "dark_oak_slab[type=top]");
                h.put(x, y, 4, "dark_oak_stairs[facing=south,half=bottom]");
                h.put(x, y, kFront - 1, "bookshelf");
                h.put(x + 1, y, kFront - 1, "bookshelf");
            }
            h.put(1, y, 6, "cartography_table");
        }
        // The roof.
        for (int k = 0; k <= 5; ++k) {
            for (int x = -1; x <= kRight + 1; ++x) {
                h.put(x, top + 1 + k, -1 + k, "deepslate_tile_stairs[facing=south,half=bottom]");
                h.put(x, top + 1 + k, kFront + 1 - k, "deepslate_tile_stairs[facing=north,half=bottom]");
                if (x == 0 || x == kRight) {
                    h.box(x, top + 1 + k, k, x, top + 1 + k, kFront - k, brick);
                }
            }
        }
        h.box(-1, top + 7, 5, kRight + 1, top + 7, 5, "deepslate_tile_slab[type=bottom]");
        h.box(3, top + 3, 3, 3, top + 9, 3, "bricks");
        // A flag on the ridge.
        h.box(kRight - 2, top + 7, 5, kRight - 2, top + 12, 5, "iron_bars");
        h.box(kRight - 5, top + 11, 5, kRight - 3, top + 12, 5, "blue_wool");
    }

    void fishing_harbour() {
        const int middle = plan_.boats_x, end = quay_ + 24;
        const int jetty = plan_.jetty_wide ? middle : middle + 1, half = 1;
        for (int z = quay_ + 1; z <= end; ++z) {
            for (int x = jetty - half; x <= jetty + half; ++x) {
                d_.put(x, 0, z, "spruce_planks");
                if (z % 6 == 0 && x != jetty) {
                    for (int y = natural_top(x, z) + 1; y < 0; ++y) {
                        d_.put(x, y, z, "spruce_log[axis=y]");
                    }
                    d_.put(x, 1, z, "spruce_fence");
                }
            }
            if (z % 12 == 0) {
                d_.put(jetty + half, 2, z, "lantern[hanging=false,waterlogged=false]");
            }
        }
        const auto boat = [&](int x, int z, std::uint64_t seed) { build_vessel(d_.part(x, kWater, z, Dir::south, Dir::west), Vessel::trawler, seed); };
        boat(jetty - half - 3, quay_ + 4, site_.seed / 3);
        if (plan_.jetty_wide) {
            boat(jetty + half + 3, quay_ + 3, site_.seed / 5 + 1);
        }
        if (plan_.jetty_wide) {
            build_vessel(d_.part(jetty - 8, kWater, end + 5), Vessel::tug, site_.seed / 7);
        } else {
            build_vessel(d_.part(jetty - half - 5, kWater, end - 1, Dir::south, Dir::west), Vessel::tug, site_.seed / 7);
        }
        // The hall where the catch is sold: open sides, tables of ice, boxes of fish.
        const int right = length_ - kBank - 3, left = std::max(right - 17, plan_.longer ? 148 : 97), z0 = quay_ - 15;
        const Draft h = d_.part(left, 0, z0);
        const int width = right - left, depth = 8;
        h.box(0, 0, 0, width, 0, depth, "polished_andesite");
        for (int x = 0; x <= width; ++x) {
            for (int z = 0; z <= depth; ++z) {
                const bool post = (z == 0 || z == depth) && (x % 5 == 0 || x == width);
                if (post) {
                    h.box(x, 1, z, x, 4, z, "stripped_spruce_log[axis=y]");
                }
                const int rise = std::min(z, depth - z) / 2;
                h.put(x, 5 + rise, z, std::min(z, depth - z) % 2 == 0 ? "cyan_terracotta" : "cyan_terracotta");
                if (x == 0 || x == width) {
                    h.box(x, 5, z, x, 5 + rise, z, "spruce_planks");
                }
            }
        }
        for (int x = 2; x < width - 1; x += 4) {
            for (const int z : {2, 6}) {
                h.box(x, 1, z, x + 1, 1, z, "packed_ice");
                h.put(x, 2, z, x % 8 == 2 ? "light_blue_carpet" : "gray_carpet");
                h.put(x + 1, 2, z, "white_carpet");
                h.put(x + 2, 1, z, "barrel[facing=up,open=false]");
            }
            h.put(x, 6, 4, "sea_lantern");
        }
        // Nets hung up to dry, lobster pots and floats along the quay.
        const int nets = left + 1;
        for (int x = nets; x <= nets + 6; ++x) {
            d_.put(x, 1, quay_ - 4, "spruce_fence");
            d_.put(x, 2, quay_ - 4, x % 3 == 0 ? "spruce_fence" : "brown_wool");
        }
        for (int x = right - 5; x < right; x += 2) {
            d_.put(x, 1, quay_ - 3, x % 4 == 0 ? "composter[level=0]" : "barrel[facing=up,open=false]");
        }
        d_.put(right, 1, quay_ - 3, "orange_wool");
    }

    void lamps() {
        for (int x = 14; x < length_ - 12; x += 26) {
            if (plan_.gate != Dir::north || std::abs(x - plan_.gate_at) > 6) {
                street_lamp(d_.part(x, 0, kRoadFrom - 1), Dir::south);
            }
        }
        for (int x = 16; x < plan_.ship_x + cargo_size().length; x += 24) {
            floodlight(d_.part(x, 0, quay_ - kApronDepth), 15);
        }
        for (int x = 12; x < length_ - 12; x += 9) {
            const std::uint64_t roll = hash_at(site_.seed, x, 9, 9);
            if (d_.get(x, 0, 5) == d_.id("grass_block[snowy=false]") && (plan_.gate != Dir::north || std::abs(x - plan_.gate_at) > 9) && natural_top(x, 5) == 0) {
                tree(d_, x, 5, climate_, roll);
            }
        }
    }

    World& w_;
    const Atlas& atlas_;
    const Site& site_;
    HarbourPlan plan_;
    Draft d_;
    Rng rng_;
    Climate climate_;
    int length_, depth_, quay_;
    BlockId water_ = d_.id("water[level=0]"), ice_ = d_.id("ice");
};

}  // namespace

}  // namespace airsea

void build_seaport(World& world, const Atlas& atlas, const Site& site) { airsea::Seaport(world, atlas, site).build(); }
