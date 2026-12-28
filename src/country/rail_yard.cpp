#include "country/rail_yard.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "country/props.hpp"
#include "country/train.hpp"
#include "detail/nature.hpp"

namespace {

// Across the yard, from its fence on the road's side. The sidings run the whole length of it.
constexpr int kRoad0 = 3, kRoad1 = 10;
constexpr int kStack0 = 19, kStack1 = 26;             // containers wait here
constexpr int kLane0 = 28, kLane1 = 33;               // lorries drive below the gantry
constexpr std::array kSidings{40, 46, 54, 60, 66};
constexpr int kLead = 60;                             // all of them join this one
constexpr int kStart = 14, kPoints = 118, kJoined = 150;
constexpr int kCrane0 = 16, kCrane1 = 50;             // the gantry's legs
constexpr int kCraneTop = 15;
// The engine shed and its turntable.
constexpr int kShed0 = 16, kShed1 = 52, kShedV0 = 71, kShedV1 = 113;
constexpr int kTableU = 104, kTableV = 92, kTableR = 14;
constexpr std::array kBays{76, 84, 92, 100, 108};

class Yard {
public:
    Yard(World& world, const Atlas& atlas, const Site& site) : w_(world), site_(site), p_(plot_of(world, site)), rng_(site.seed) {
        const bool along_x = p_.dir(Way::ahead) == Dir::east || p_.dir(Way::ahead) == Dir::west;
        length_ = along_x ? site.width() : site.depth();
        width_ = along_x ? site.depth() : site.width();
        front_on_side_ = site.front == p_.dir(Way::left);
        dry_ = atlas.climate(site.x0, site.z0) == Climate::dry;
        ballast_ = w_.mix({{"gravel", 5}, {"andesite", 3}, {"tuff", 1}});
        cinders_ = w_.mix({{"tuff", 4}, {"gravel", 3}, {"coarse_dirt", 1}});
        asphalt_ = w_.mix({{"gray_concrete", 8}, {"cyan_terracotta", 1}});
        concrete_ = w_.mix({{"smooth_stone", 3}, {"light_gray_concrete", 3}, {"andesite", 1}});
        brick_ = w_.mix({{"bricks", 6}, {"granite", 1}});
    }

    void run() {
        ground();
        roads();
        sidings();
        engine_tracks();
        shed();
        turntable();
        wagons();
        containers();
        crane();
        signal_box();
        coal_and_water();
        office();
        fence();
        lights();
    }

private:
    // u runs along the longer side, and v = 0 is the road's side whenever that side is a long one.
    static Plot plot_of(World& world, const Site& site) {
        const bool front_x = site.front == Dir::east || site.front == Dir::west;
        const bool long_x = site.width() >= site.depth();
        const Dir inwards = opposite(site.front);
        const Dir ahead = front_x == long_x ? inwards : turn(inwards, 3), right = turn(ahead, 1);
        const int x = dx(ahead) + dx(right) > 0 ? site.x0 : site.x1, z = dz(ahead) + dz(right) > 0 ? site.z0 : site.z1;
        return {world, x, site.ground, z, ahead};
    }

    void ground() {
        for (int v = 0; v < width_; ++v) {
            for (int u = 0; u < length_; ++u) {
                p_.put(u, -1, v, "stone");
                const bool yard = u >= kStart - 3 && u < length_ - 3 && v >= kRoad1 + 2 && v < width_ - 5;
                p_.put(u, 0, v, yard ? cinders_ : Mix(w_.id(dry_ ? "coarse_dirt" : "grass_block[snowy=false]")));
            }
        }
    }

    void roads() {
        p_.box(3, 0, kRoad0, length_ - 4, 0, kRoad1, asphalt_);
        for (int u = 6; u < length_ - 6; ++u) {
            if (u % 9 < 5) {
                p_.put(u, 0, (kRoad0 + kRoad1) / 2, "yellow_concrete");
            }
        }
        if (!front_on_side_) {
            p_.box(3, 0, kRoad0, 10, 0, width_ / 2 + 4, asphalt_);
        }
        // The lorries' lane below the gantry, in at one end and out at the other.
        p_.box(kStart, 0, kStack0 - 1, 114, 0, kLane1 + 1, concrete_);
        p_.box(kStart, 0, kLane0, 114, 0, kLane1, asphalt_);
        for (const int u : {kStart, 107}) {
            p_.box(u, 0, kRoad1, u + 7, 0, kLane1, asphalt_);
        }
        for (int u = kStart + 8; u < 106; ++u) {
            for (const int v : {kLane0, kLane1}) {
                p_.put(u, 0, v, "yellow_concrete");
            }
        }
    }

    // A track whose middle at u is given by a function; its rails stay unbroken where it bends.
    template <typename Middle>
    void track(int u0, int u1, const Middle& middle) {
        const auto at = [&](int u) { return static_cast<int>(std::lround(middle(u))); };
        for (int u = u0; u <= u1; ++u) {
            for (int k = -3; k <= 3; ++k) {
                const BlockId there = p_.get(u, 0, at(u) + k);
                if (there != sleeper_) {
                    p_.put(u, 0, at(u) + k, u % 2 == 0 && std::abs(k) <= 2 ? Mix(sleeper_) : ballast_);
                }
            }
        }
        for (int u = u0; u <= u1; ++u) {
            for (const int k : {-1, 1}) {
                p_.put(u, 1, at(u) + k, "polished_deepslate_slab[type=bottom]");
            }
        }
    }

    void sidings() {
        for (const int v : kSidings) {
            track(kStart, v == kLead ? length_ - 7 : kJoined, [&](int u) { return lerp(v, kLead, smoothstep(kPoints, kJoined, u)); });
            buffer_stop(p_.at(0, 0, v), kStart, 0);
            if (v != kLead) {
                p_.put(kPoints + 4, 1, v + (v < kLead ? -3 : 3), "red_concrete");
                p_.put(kPoints + 4, 2, v + (v < kLead ? -3 : 3), "polished_deepslate_wall");
            }
        }
        buffer_stop(p_.at(length_ - 6, 0, kLead, Way::back), 0, 0);
    }

    void engine_tracks() {
        const int table0 = kTableU - kTableR, table1 = kTableU + kTableR;
        for (const int v : kBays) {
            track(kShed0 + 3, table0 - 1, [&](int u) { return lerp(v, kTableV, smoothstep(kShed1 + 4, table0 - 2, u)); });
        }
        track(table1 + 1, length_ - 10, [&](int u) { return lerp(kTableV, kLead, smoothstep(table1 + 2, length_ - 12, u)); });
    }

    // Brick, with five doors for engines, high windows, and a saw-tooth of smoke vents.
    void shed() {
        constexpr int kEaves = 9;
        for (int v = kShedV0; v <= kShedV1; ++v) {
            for (int u = kShed0; u <= kShed1; ++u) {
                const bool back = u == kShed0, front = u == kShed1, side = v == kShedV0 || v == kShedV1;
                const auto from_bay = [&] {
                    int least = 99;
                    for (const int bay : kBays) {
                        least = std::min(least, std::abs(v - bay));
                    }
                    return least;
                }();
                if (from_bay > 1 && !(from_bay <= 2 && u % 2 == 0)) {
                    p_.put(u, 0, v, concrete_);
                }
                for (int h = 1; h <= kEaves; ++h) {
                    const int along = side ? u - kShed0 : v - kShedV0;
                    if (front && from_bay <= 3) {
                        // An arch over each track.
                        const bool open = h <= 7 && !(from_bay == 3 && h == 7);
                        if (!open) {
                            p_.put(u, h, v, "stone_bricks");
                        } else if (h > 1 || from_bay > 1) {
                            p_.put(u, h, v, air);
                        }
                    } else if (back || front || side) {
                        const int across = std::abs(along % 6 - 3);
                        const bool window = !front && h >= 3 && h <= 7 && across <= 1 && !(across == 1 && h == 7);
                        p_.put(u, h, v, h == 1 || h == kEaves || along % 6 == 0 ? Mix(w_.id("stone_bricks")) : window ? Mix(w_.id("light_gray_stained_glass")) : brick_);
                    }
                }
                // One ridge over each bay.
                const int rise = 3 - std::min(3, from_bay);
                const bool vent = from_bay == 0 && u > kShed0 + 2 && u < kShed1 - 2;
                if (front || back) {
                    for (int h = kEaves + 1; h <= kEaves + rise; ++h) {
                        p_.put(u, h, v, brick_);
                    }
                }
                p_.put(u, kEaves + 1 + rise, v, vent && u % 6 < 3 ? "glass" : from_bay == 4 || from_bay == 5 ? "polished_deepslate" : "deepslate_tiles");
                if (vent && u % 12 == 0) {
                    p_.box(u, kEaves + 5, v, u, kEaves + 6, v, "polished_deepslate_wall");
                }
                if (u % 12 == 4 && from_bay == 4 && !side) {
                    p_.box(u, 1, v, u, kEaves + 1, v, "polished_andesite");
                    p_.put(u + 1, 6, v, "sea_lantern");
                    p_.put(u - 1, 6, v, "sea_lantern");
                }
            }
        }
        // A number over every door: as many white marks as its place in the row.
        for (std::size_t bay = 0; bay < kBays.size(); ++bay) {
            for (int n = 0; n <= static_cast<int>(bay); ++n) {
                p_.put(kShed1, kEaves, kBays[bay] - 2 + n, "white_concrete");
            }
        }
        // Work benches along the back wall, with stairs into nothing kept out of the way.
        for (int v = kShedV0 + 2; v < kShedV1 - 1; ++v) {
            if (v % 8 == 0) {
                p_.put(kShed0 + 1, 1, v, "smithing_table");
                p_.put(kShed0 + 1, 1, v + 1, "barrel[facing=up,open=false]");
                p_.put(kShed0 + 1, 1, v - 1, "iron_block");
                p_.put(kShed0 + 1, 2, v - 1, "lantern[hanging=false]");
            }
        }
        // A side door for people.
        p_.put(kShed0 + 9, 1, kShedV0, p_.facing("dark_oak_door", Way::right, "half=lower,hinge=left,open=false,powered=false"));
        p_.put(kShed0 + 9, 2, kShedV0, p_.facing("dark_oak_door", Way::right, "half=upper,hinge=left,open=false,powered=false"));
        // Engines at home.
        const std::array colours{"black", "green", "blue"};
        steam_engine(p_.at(kShed0 + 6, 0, kBays[0]), colours[rng_.bits() % 3]);
        steam_engine(p_.at(kShed0 + 6, 0, kBays[3]), colours[rng_.bits() % 3]);
        diesel(p_.at(kShed0 + 10, 0, kBays[4]), "orange");
        diesel(p_.at(kShed0 + 24, 0, kBays[1]), "green");
    }

    // A round pit two blocks deep with a bridge across it, set for the middle track.
    void turntable() {
        for (int a = -kTableR - 1; a <= kTableR + 1; ++a) {
            for (int b = -kTableR - 1; b <= kTableR + 1; ++b) {
                const double r = std::hypot(a, b);
                const int u = kTableU + a, v = kTableV + b;
                if (r > kTableR + 0.8) {
                    continue;
                }
                const bool wall = r > kTableR - 0.4;
                p_.put(u, -3, v, "stone");
                p_.put(u, -2, v, wall ? Mix(w_.id("stone_bricks")) : r > kTableR - 2.4 && r < kTableR - 1.2 ? Mix(w_.id("polished_deepslate")) : concrete_);
                for (int h = -1; h <= 0; ++h) {
                    p_.put(u, h, v, wall ? "stone_bricks" : "air");
                }
                p_.put(u, 1, v, air);
            }
        }
        for (int a = -kTableR; a <= kTableR; ++a) {
            for (int b = -3; b <= 3; ++b) {
                const bool rim = std::hypot(a, b) > kTableR - 0.4;
                p_.put(kTableU + a, 0, kTableV + b, std::abs(b) == 3 ? "polished_deepslate" : std::abs(b) <= 2 && a % 2 == 0 ? "spruce_planks" : "polished_andesite");
                if (!rim && std::abs(b) <= 1) {
                    p_.put(kTableU + a, -1, kTableV + b, "polished_deepslate");
                }
                if (std::abs(b) == 1) {
                    p_.put(kTableU + a, 1, kTableV + b, "polished_deepslate_slab[type=bottom]");
                } else if (std::abs(b) == 3 && !rim) {
                    p_.put(kTableU + a, 1, kTableV + b, "iron_bars");
                }
            }
        }
        p_.box(kTableU, -1, kTableV - 1, kTableU, -1, kTableV + 1, "iron_block");
        // The driver's cabin at one end.
        for (int h = 1; h <= 3; ++h) {
            p_.put(kTableU + 9, h, kTableV + 4, h == 2 ? "glass" : "red_concrete");
        }
        p_.put(kTableU + 9, 0, kTableV + 4, "polished_andesite");
        p_.put(kTableU + 9, 4, kTableV + 4, "smooth_stone_slab[type=bottom]");
        if (rng_.chance(0.5)) {
            steam_engine(p_.at(kTableU - 13, 0, kTableV), "black");
        }
    }

    void wagons() {
        // Goods trains made up on the sidings; some places are left empty.
        for (const int v : {54, 60, 66}) {
            const int from = kStart + 3 + rng_.pick(0, 10), many = rng_.pick(3, 5);
            if (v == kLead) {
                diesel(p_.at(kPoints + 34, 0, v), "orange");
                continue;
            }
            const auto first = static_cast<int>(rng_.bits() % 5);
            for (int n = 0; n < many; ++n) {
                // Never two of a kind in a row.
                static constexpr std::array kKinds{Wagon::tank, Wagon::coal, Wagon::timber, Wagon::van, Wagon::cars};
                const int u = from + n * (kWagon + 2);
                wagon(p_.at(u, 0, v), kKinds[static_cast<std::size_t>((first + n) % 5)], rng_.bits());
                if (n + 1 < many) {
                    p_.box(u + kWagon, 1, v, u + kWagon + 1, 1, v, "polished_blackstone");
                }
            }
        }
        for (int n = 0; n < 5; ++n) {
            if (n != 3) {
                wagon(p_.at(kStart + 4 + n * (kWagon + 2), 0, kSidings[0]), Wagon::containers, rng_.bits());
            }
        }
        diesel(p_.at(kStart + 4 + 5 * (kWagon + 2), 0, kSidings[0]), "green");
    }

    void containers() {
        static constexpr std::array<std::string_view, 6> kColours{"red", "blue", "green", "orange", "cyan", "light_gray"};
        for (int bay = 0; bay < 10; ++bay) {
            for (const int v : {kStack0, kStack0 + 4}) {
                const int u = kStart + 10 + bay * 8, high = rng_.pick(0, 3);
                for (int n = 0; n < high; ++n) {
                    container(p_.at(u, n * 3, v), kColours[static_cast<std::size_t>(rng_.pick(0, 5))]);
                }
            }
        }
        for (const int u : {kStart + 24, 86}) {
            parked_truck(p_.at(u, 0, kLane0 + 1), u < 50 ? "blue" : "white");
        }
    }

    // 6 long, 3 wide and 3 high, with ribs along its sides.
    void container(const Plot& c, std::string_view colour) const {
        const std::string smooth = std::string(colour) + "_concrete", rib = std::string(colour) + "_terracotta";
        for (int u = 0; u < 6; ++u) {
            for (int v = 0; v < 3; ++v) {
                for (int h = 1; h <= 3; ++h) {
                    c.put(u, h, v, h == 2 && v != 1 && u % 2 == 1 ? rib : smooth);
                }
            }
        }
        for (const int v : {0, 2}) {
            c.put(5, 2, v, "iron_block");
        }
    }

    // It runs on its own rails over the stacks, the lorries and the first two tracks.
    void crane() {
        const int u0 = kStart + 46, u1 = u0 + 9;
        for (const int v : {kCrane0, kCrane1}) {
            for (int u = kStart; u <= 112; ++u) {
                p_.put(u, 0, v, "smooth_stone");
                p_.put(u, 1, v, "polished_deepslate_slab[type=bottom]");
            }
            for (const int u : {u0, u1}) {
                p_.box(u - 1, 1, v, u + 1, 2, v, "yellow_concrete");
                p_.box(u, 3, v, u, kCraneTop, v, "yellow_concrete");
            }
            p_.box(u0, 6, v, u1, 6, v, "yellow_concrete");
            p_.box(u0, kCraneTop, v, u1, kCraneTop, v, "yellow_concrete");
        }
        for (int v = kCrane0 - 3; v <= kCrane1 + 3; ++v) {
            for (const int u : {u0 + 2, u1 - 2}) {
                p_.put(u, kCraneTop + 1, v, "yellow_concrete");
                p_.put(u, kCraneTop + 2, v, v % 4 == 0 ? "yellow_concrete" : "iron_bars");
                p_.put(u, kCraneTop + 3, v, v % 6 < 3 ? "yellow_concrete" : "black_concrete");
            }
        }
        // The trolley, with a container on its way to the train.
        const int at = kSidings[1] - 1;
        p_.box(u0 + 2, kCraneTop + 1, at, u1 - 2, kCraneTop + 1, at + 2, "gray_concrete");
        p_.box(u0 + 3, kCraneTop + 2, at, u1 - 3, kCraneTop + 3, at + 2, "white_concrete");
        for (const int u : {u0 + 3, u1 - 3}) {
            p_.box(u, 10, at + 1, u, kCraneTop, at + 1, "iron_chain[axis=y]");
        }
        p_.box(u0 + 2, 9, at, u1 - 2, 9, at + 2, "yellow_concrete");
        container(p_.at(u0 + 2, 5, at), "orange");
        // The driver looks down through glass.
        p_.box(u1, kCraneTop - 3, kCrane1 - 3, u1 + 2, kCraneTop - 1, kCrane1 - 1, "light_blue_stained_glass");
        p_.box(u1, kCraneTop, kCrane1 - 3, u1 + 2, kCraneTop, kCrane1 - 1, "white_concrete");
        p_.box(u0, 7, kCrane1 + 1, u0, kCraneTop, kCrane1 + 1, p_.facing("ladder", Way::right, "waterlogged=false"));
        p_.box(u0, 1, kCrane1 + 1, u0, 6, kCrane1 + 1, p_.facing("ladder", Way::right, "waterlogged=false"));
    }

    // Brick below and glass above, where the points can be seen, with a stair up its side.
    void signal_box() {
        const Plot b = p_.at(154, 0, 40);
        for (int u = 0; u <= 9; ++u) {
            for (int v = 0; v <= 6; ++v) {
                const bool wall = u == 0 || u == 9 || v == 0 || v == 6, corner = (u == 0 || u == 9) && (v == 0 || v == 6);
                b.put(u, 0, v, "smooth_stone");
                for (int h = 1; h <= 8; ++h) {
                    if (wall) {
                        b.put(u, h, v, h <= 4 ? brick_ : corner ? Mix(w_.id("white_concrete")) : h == 5 ? Mix(w_.id("spruce_planks")) : h == 8 ? Mix(w_.id("white_concrete")) : Mix(w_.id("glass")));
                    }
                }
                b.put(u, 4, v, wall ? "stone_bricks" : "spruce_planks");
            }
        }
        for (int u = -1; u <= 10; ++u) {
            for (int k = 0; k < 4; ++k) {
                b.put(u, 9 + k, -1 + k, b.facing("deepslate_tile_stairs", Way::right, "half=bottom"));
                b.put(u, 9 + k, 7 - k, b.facing("deepslate_tile_stairs", Way::left, "half=bottom"));
                if (u == 0 || u == 9) {
                    b.box(u, 9 + k, k, u, 9 + k, 6 - k, "spruce_planks");
                }
            }
            b.put(u, 12, 3, "deepslate_tiles");
        }
        // A row of levers towards the tracks, a desk and a stove.
        for (int u = 2; u <= 7; ++u) {
            b.put(u, 5, 5, u % 2 == 0 ? "red_concrete" : "polished_blackstone");
            b.put(u, 6, 5, "lever[face=floor,facing=north,powered=false]");
        }
        b.put(1, 5, 1, "furnace[facing=south,lit=false]");
        b.put(7, 5, 1, "cartography_table");
        b.put(4, 8, 3, "lantern[hanging=true]");
        b.put(4, 9, 3, "spruce_planks");
        for (int step = 0; step < 4; ++step) {
            for (const int v : {2, 3}) {
                b.box(-5 + step, 1, v, -5 + step, step, v, step == 0 ? "air" : "stone_bricks");
                b.put(-5 + step, step + 1, v, b.facing("stone_brick_stairs", Way::ahead, "half=bottom"));
            }
        }
        b.box(-1, 1, 2, -1, 4, 3, "stone_bricks");
        b.put(0, 5, 3, b.facing("spruce_door", Way::ahead, "half=lower,hinge=right,open=false,powered=false"));
        b.put(0, 6, 3, b.facing("spruce_door", Way::ahead, "half=upper,hinge=right,open=false,powered=false"));
    }

    void coal_and_water() {
        // A round tank on brick legs, with a spout over the track to the turntable.
        const Plot tank = p_.at(132, 0, 104);
        for (int u = -4; u <= 4; ++u) {
            for (int v = -4; v <= 4; ++v) {
                const double r = std::hypot(u, v);
                if (r > 4.4) {
                    continue;
                }
                const bool skin = r > 3.4;
                if (std::abs(u) == 3 && std::abs(v) == 3) {
                    tank.box(u, 1, v, u, 6, v, "bricks");
                }
                tank.put(u, 7, v, "polished_deepslate");
                for (int h = 8; h <= 12; ++h) {
                    tank.put(u, h, v, skin ? (h == 8 || h == 12 ? "polished_deepslate" : "spruce_planks") : h == 12 ? "water[level=0]" : "stone");
                }
            }
        }
        for (const auto& [u, v] : {std::pair{3, 3}, {3, -3}, {-3, 3}, {-3, -3}}) {
            tank.box(u, 1, v, u, 6, v, "bricks");
        }
        tank.box(0, 1, 0, 0, 6, 0, "polished_deepslate_wall");
        // Coal, in bays between walls of old sleepers, with a loader on a ramp.
        for (int bay = 0; bay < 3; ++bay) {
            const Plot c = p_.at(144 + bay * 9, 0, 100);
            for (int u = 0; u <= 8; ++u) {
                for (int v = 0; v <= 10; ++v) {
                    const bool wall = u == 0 || u == 8 || v == 10;
                    if (wall) {
                        c.box(u, 1, v, u, 3, v, "stripped_dark_oak_wood");
                        continue;
                    }
                    const double heap = 3.6 - std::hypot(u - 4, v - 6) * 0.75 + unit_at(site_.seed, u, bay, v) * 0.7;
                    const char* what = bay == 1 ? "polished_andesite" : "coal_block";
                    for (int h = 1; h <= static_cast<int>(heap); ++h) {
                        c.put(u, h, v, bay == 2 ? "coarse_dirt" : what);
                    }
                }
            }
        }
    }

    void office() {
        HallLook look;
        look.wall = "bricks";
        look.frame = "white_concrete";
        look.trim = "green_concrete";
        const Plot hall = p_.at(122, 0, 16);
        glass_hall(hall, 22, 12, 5, look);
        furnish_restaurant(hall, 22, 12);
        p_.box(148, 0, 12, 173, 0, 20, asphalt_);
        parking_row(p_.at(149, 0, 13), 6, 0.7, rng_);
        p_.box(120, 0, kRoad1, 146, 0, 15, concrete_);
        for (const int u : {124, 142}) {
            bench(p_.at(u, 0, 13, Way::left));
        }
    }

    // Railings with an opening where the drive comes in, and trees along the far side.
    void fence() {
        const int gate_u = length_ / 2, gate_v = width_ / 2;
        const auto open = [&](int u, int v) { return front_on_side_ ? v == 0 && std::abs(u - gate_u) <= 5 : u == 0 && std::abs(v - gate_v) <= 5; };
        for (int u = 0; u < length_; ++u) {
            for (int v = 0; v < width_; ++v) {
                if (u != 0 && v != 0 && u != length_ - 1 && v != width_ - 1) {
                    continue;
                }
                if (open(u, v)) {
                    if (front_on_side_) {
                        p_.box(u, 0, 0, u, 0, kRoad0, asphalt_);
                    } else {
                        p_.box(0, 0, v, 3, 0, v, asphalt_);
                    }
                    continue;
                }
                const int along = u == 0 || u == length_ - 1 ? v : u;
                p_.put(u, 1, v, along % 6 == 0 ? "stone_bricks" : "iron_bars");
                p_.put(u, 2, v, along % 6 == 0 ? "stone_brick_wall" : "iron_bars");
            }
        }
        if (!dry_) {
            for (int u = 6; u < length_ - 6; u += 9) {
                const int at = u + rng_.pick(0, 3);
                grow_tree(w_, p_.x(at, width_ - 3), p_.y() + 1, p_.z(at, width_ - 3), rng_.chance(0.5) ? Tree::birch : Tree::spruce, Rng(rng_.bits()));
            }
        }
    }

    // Tall lamps between the tracks.
    void lights() {
        for (int u = kStart + 16; u < kPoints; u += 28) {
            for (const int v : {50, 70}) {
                p_.box(u, 1, v, u, 12, v, "light_gray_concrete");
                p_.box(u - 1, 13, v - 1, u + 1, 13, v + 1, "smooth_stone_slab[type=bottom]");
                for (const auto& [a, b] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                    p_.put(u + a, 12, v + b, "sea_lantern");
                }
            }
        }
        for (int u = 20; u < length_ - 8; u += 24) {
            lamp_post(p_.at(u, 0, 2), 6, Way::right);
        }
    }

    World& w_;
    const Site& site_;
    Plot p_;
    Rng rng_;
    int length_, width_;
    bool front_on_side_, dry_;
    BlockId sleeper_ = w_.id("spruce_planks");
    Mix ballast_, cinders_, asphalt_, concrete_, brick_;
};

}  // namespace

void build_rail_yard(World& world, const Atlas& atlas, const Site& site) { Yard(world, atlas, site).run(); }
