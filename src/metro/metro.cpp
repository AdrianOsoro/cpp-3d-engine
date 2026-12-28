#include "metro/metro.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <vector>

#include "core/connect.hpp"
#include "metro/bus_stops.hpp"
#include "core/settle.hpp"
#include "detail/nature.hpp"
#include "metro/tower.hpp"

namespace {

constexpr int kBlock = 64;       // from one street to the next
constexpr int kMiddle = 256;     // where the freeway crosses, as a boulevard
constexpr int kLanes = 3;        // half of a street's roadway
constexpr int kKerb = 6;         // half of a street with its pavements
constexpr int kBoulevard = 12, kBoulevardKerb = 15;
constexpr int kFirst = 64, kLast = 448;
constexpr int kStoreyHeight = 4;

struct Area {
    int x0, z0, x1, z1;
    int width() const { return x1 - x0 + 1; }
    int depth() const { return z1 - z0 + 1; }
};

class Metro {
public:
    Metro(World& world, const Atlas& atlas)
        : w_(world), atlas_(atlas), site_(*atlas.city(world.x0() / region_size, world.z0() / region_size)), y_(site_.ground),
          rng_(hash_at(stream_seed(atlas.seed(), "metro"), site_.region_x, 0, site_.region_z)) {
        asphalt_ = w_.mix({{"gray_concrete", 8}, {"cyan_terracotta", 1}});
        pavement_ = w_.mix({{"smooth_stone", 5}, {"light_gray_concrete", 2}, {"andesite", 1}});
        looks();
    }

    void build() {
        ground();
        streets();
        for (int i = 0; i < 6; ++i) {
            for (int k = 0; k < 6; ++k) {
                block(i, k);
            }
        }
        outskirts();
        street_furniture();
        metro::build_bus_stops(w_, buses_, y_);
        settle_plants(w_);
        connect_blocks(w_);
    }

private:
    void set(int x, int h, int z, BlockId block) { w_.set(w_.x0() + x, y_ + h, w_.z0() + z, block); }
    void set(int x, int h, int z, std::string_view state) { set(x, h, z, w_.id(state)); }
    void set(int x, int h, int z, const Mix& mix) { set(x, h, z, mix.at(w_.x0() + x, y_ + h, w_.z0() + z)); }
    BlockId get(int x, int h, int z) const { return w_.get(w_.x0() + x, y_ + h, w_.z0() + z); }

    void looks() {
        const auto add = [&](std::initializer_list<std::pair<std::string_view, double>> wall, std::string_view band, std::string_view window, int every, bool full, std::string stairs, std::string awning) {
            looks_.push_back({w_.mix(wall), w_.id(band), w_.id(window), every, full, std::move(stairs), std::move(awning)});
        };
        switch (site_.character) {
            case Character::brick:
                add({{"bricks", 6}, {"granite", 1}}, "smooth_stone", "glass", 3, false, "brick_stairs", "red");
                add({{"mud_bricks", 5}, {"packed_mud", 1}}, "cut_sandstone", "gray_stained_glass", 4, false, "mud_brick_stairs", "green");
                add({{"deepslate_bricks", 5}, {"deepslate_tiles", 2}}, "polished_deepslate", "light_gray_stained_glass", 4, false, "deepslate_brick_stairs", "orange");
                add({{"stone_bricks", 5}, {"andesite", 1}}, "polished_andesite", "cyan_stained_glass", 5, true, "stone_brick_stairs", "blue");
                break;
            case Character::sandstone:
                add({{"smooth_sandstone", 5}, {"cut_sandstone", 2}}, "chiseled_sandstone", "light_blue_stained_glass", 4, false, "smooth_sandstone_stairs", "orange");
                add({{"white_concrete", 4}, {"calcite", 1}}, "smooth_sandstone", "blue_stained_glass", 5, true, "sandstone_stairs", "yellow");
                add({{"terracotta", 3}, {"orange_terracotta", 1}}, "cut_sandstone", "glass", 3, false, "red_sandstone_stairs", "cyan");
                break;
            case Character::garden:
                add({{"white_concrete", 5}, {"smooth_quartz", 2}}, "stripped_birch_wood", "green_stained_glass", 4, true, "birch_stairs", "lime");
                add({{"calcite", 3}, {"white_concrete", 3}}, "moss_block", "glass", 5, false, "smooth_quartz_stairs", "green");
                add({{"stripped_oak_wood", 4}, {"oak_planks", 1}}, "white_concrete", "light_blue_stained_glass", 4, false, "oak_stairs", "pink");
                break;
            default:
                add({{"light_gray_concrete", 1}}, "white_concrete", "light_blue_stained_glass", 6, true, "smooth_quartz_stairs", "blue");
                add({{"gray_concrete", 1}}, "black_concrete", "cyan_stained_glass", 4, true, "polished_deepslate_stairs", "white");
                add({{"smooth_quartz", 1}}, "smooth_quartz", "blue_stained_glass", 5, true, "smooth_quartz_stairs", "red");
                add({{"white_concrete", 4}, {"light_gray_concrete", 1}}, "gray_concrete", "gray_stained_glass", 3, false, "andesite_stairs", "purple");
        }
    }

    // How far this line is from the nearest street running each way; the first matching street decides.
    struct Street {
        int off = 1000;      // signed distance from the middle
        bool boulevard = false;
        bool on(bool kerb) const { return std::abs(off) <= (boulevard ? (kerb ? kBoulevardKerb : kBoulevard) : (kerb ? kKerb : kLanes)); }
    };
    static Street street_at(int across, int along) {
        const int line = (across + kBlock / 2) / kBlock * kBlock;
        if (line < kFirst || line > kLast) {
            return {};
        }
        // Only the through roads leave the city.
        const bool through = line == kMiddle || line == kMiddle - 2 * kBlock || line == kMiddle + 2 * kBlock;
        if (!through && (along < kFirst - kKerb || along > kLast + kKerb)) {
            return {};
        }
        return {across - line, line == kMiddle};
    }

    void ground() {
        const BlockId bedrock = w_.id("bedrock"), stone = w_.id("stone"), dirt = w_.id("dirt"), water = w_.id("water[level=0]");
        const Climate climate = atlas_.climate(site_.x, site_.z);
        const Mix soil = climate == Climate::dry ? w_.mix({{"sand", 4}, {"coarse_dirt", 1}}) : w_.mix({{"grass_block[snowy=false]", 14}, {"moss_block", 1}});
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int top = static_cast<int>(atlas_.ground(w_.x0() + x + 0.5, w_.z0() + z + 0.5));
                for (int y = bottom_y; y <= std::min(top, y_); ++y) {
                    w_.set(w_.x0() + x, y, w_.z0() + z, y == bottom_y ? bedrock : y > y_ - 4 ? dirt : stone);
                }
                for (int y = top + 1; y <= sea_level; ++y) {
                    w_.set(w_.x0() + x, y, w_.z0() + z, water);
                }
                set(x, 0, z, soil);
            }
        }
    }

    void streets() {
        const BlockId white = w_.id("white_concrete"), yellow = w_.id("yellow_concrete"), grass = w_.id("grass_block[snowy=false]"), kerb = w_.id("polished_andesite");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const Street ns = street_at(x, z), ew = street_at(z, x);
                const bool road_ns = ns.on(false), road_ew = ew.on(false);
                if (!ns.on(true) && !ew.on(true)) {
                    continue;
                }
                if (road_ns && road_ew) {
                    set(x, 0, z, asphalt_);
                    continue;
                }
                if (!road_ns && !road_ew) {
                    set(x, 0, z, pavement_);
                    continue;
                }
                const Street& street = road_ns ? ns : ew;
                const Street& other = road_ns ? ew : ns;
                const int a = std::abs(street.off), along = road_ns ? z : x;
                const int beyond = std::abs(other.off) - (other.boulevard ? kBoulevard : kLanes);  // from the crossing's edge
                if (beyond >= 1 && beyond <= 3) {
                    set(x, 0, z, (street.off + 100) % 2 == 0 ? Mix(white) : asphalt_);  // zebra crossing
                } else if (beyond == 4 && street.off != 0) {
                    set(x, 0, z, white);  // stop line
                } else if (street.boulevard) {
                    if (a == 0 && beyond > 4) {
                        set(x, 0, z, grass);
                        set(x, 1, z, along % 24 == 0 ? "polished_deepslate_wall" : "azalea_leaves[persistent=true]");
                    } else {
                        set(x, 0, z, a == 1 ? Mix(yellow) : a == 6 && along % 9 < 4 ? Mix(white) : a == 10 ? Mix(white) : a >= 11 ? Mix(kerb) : asphalt_);
                    }
                } else {
                    set(x, 0, z, a == 0 && along % 8 < 5 ? Mix(yellow) : asphalt_);
                }
            }
        }
    }

    // The buildable part of a city block.
    static Area block_area(int i, int k) {
        const auto span = [](int n) {
            const int a = kFirst + n * kBlock, b = a + kBlock;
            return std::pair{a + (a == kMiddle ? kBoulevardKerb : kKerb) + 1, b - (b == kMiddle ? kBoulevardKerb : kKerb) - 1};
        };
        const auto [x0, x1] = span(i);
        const auto [z0, z1] = span(k);
        return {x0, z0, x1, z1};
    }

    void block(int i, int k) {
        const Area area = block_area(i, k);
        const double cx = i - 2.5, cz = k - 2.5;
        const double out = std::max(std::abs(cx), std::abs(cz));  // 0.5 in the middle, 2.5 at the edge
        const double roll = rng_.unit();
        if (out < 1) {
            if (i == 2 && k == 3) {
                plaza(area);
            } else {
                downtown(area);
            }
        } else if (out < 2) {
            if (roll < 0.2) {
                park(area);
            } else if (roll < 0.45) {
                downtown(area);
            } else if (roll < 0.55) {
                car_park(area);
            } else {
                flats(area);
            }
        } else if (roll < 0.12) {
            park(area);
        } else if (roll < 0.22) {
            fuel_station(area);
        } else if (roll < 0.3) {
            stadium(area);
        } else if (roll < 0.55) {
            flats(area);
        } else {
            suburb(area);
        }
    }

    void pave(const Area& area, const Mix& mix) {
        for (int z = area.z0; z <= area.z1; ++z) {
            for (int x = area.x0; x <= area.x1; ++x) {
                set(x, 0, z, mix);
            }
        }
    }

    void raise(const Area& a, int floors, Inside inside, bool shops, Dir front, Outline outline) {
        const TowerPlan plan{w_.x0() + a.x0, w_.z0() + a.z0, w_.x0() + a.x1, w_.z0() + a.z1, y_, std::min(floors, (top_y - 24 - y_) / kStoreyHeight), outline, inside, shops, front};
        build_tower(w_, plan, looks_[next_look_++ % looks_.size()], Rng(rng_.bits()));
    }

    void downtown(const Area& area) {
        pave(area, pavement_);
        static constexpr std::array kOutlines{Outline::box, Outline::chamfered, Outline::round, Outline::stepped};
        const int floors = rng_.pick(18, 38);
        if (rng_.chance(0.45)) {
            const int inset = rng_.pick(5, 8);
            raise({area.x0 + inset, area.z0 + inset, area.x1 - inset, area.z1 - inset}, floors, Inside::offices, rng_.chance(0.4), rng_.chance(0.5) ? Dir::south : Dir::north, rng_.of(kOutlines));
            corner_trees(area);
            return;
        }
        // Two smaller towers with a court between them.
        const int middle = (area.x0 + area.x1) / 2;
        const int inset = 4;
        raise({area.x0 + inset, area.z0 + inset + 2, middle - 3, area.z1 - inset - 2}, floors, Inside::offices, true, Dir::south, rng_.of(kOutlines));
        raise({middle + 3, area.z0 + inset + 2, area.x1 - inset, area.z1 - inset - 2}, floors * rng_.pick(5, 9) / 10, Inside::flats, true, Dir::north, rng_.of(kOutlines));
        corner_trees(area);
    }

    void corner_trees(const Area& area) {
        for (const auto& [x, z] : {std::pair{area.x0 + 2, area.z0 + 2}, std::pair{area.x1 - 2, area.z0 + 2}, std::pair{area.x0 + 2, area.z1 - 2}, std::pair{area.x1 - 2, area.z1 - 2}}) {
            planted_tree(x, z, Tree::birch);
        }
    }

    void planted_tree(int x, int z, Tree kind) {
        if (get(x, 1, z) != air || get(x, 6, z) != air) {
            return;
        }
        set(x, 0, z, "grass_block[snowy=false]");
        grow_tree(w_, w_.x0() + x, y_ + 1, w_.z0() + z, kind, Rng(rng_.bits()));
    }

    void flats(const Area& area) {
        // Four buildings round a shared garden.
        const int half_x = area.width() / 2 - 2, half_z = area.depth() / 2 - 2;
        for (int i = 0; i < 4; ++i) {
            const int x0 = i % 2 == 0 ? area.x0 + 1 : area.x1 - half_x + 1, z0 = i < 2 ? area.z0 + 1 : area.z1 - half_z + 1;
            const Area lot{x0, z0, x0 + half_x - 2, z0 + half_z - 2};
            raise(lot, rng_.pick(3, 9), Inside::flats, rng_.chance(0.6), i < 2 ? Dir::north : Dir::south, rng_.chance(0.75) ? Outline::box : Outline::chamfered);
        }
    }

    void plaza(const Area& area) {
        pave(area, w_.mix({{"polished_diorite", 3}, {"polished_andesite", 2}, {"smooth_stone", 2}}));
        const int cx = (area.x0 + area.x1) / 2, cz = (area.z0 + area.z1) / 2;
        const BlockId water = w_.id("water[level=0]"), rim = w_.id("smooth_quartz");
        for (int z = -9; z <= 9; ++z) {
            for (int x = -9; x <= 9; ++x) {
                const double d = std::hypot(x, z);
                if (d < 9.4) {
                    set(cx + x, 1, cz + z, d > 8.3 ? rim : water);
                    set(cx + x, 0, cz + z, rim);
                }
            }
        }
        // A twisting sculpture.
        for (int h = 1; h <= 22; ++h) {
            const double angle = h * 0.33;
            const double r = 3.4 * (1 - h / 30.0);
            for (const double turn : {0.0, 2.094, 4.189}) {
                const int x = cx + static_cast<int>(std::lround(std::cos(angle + turn) * r)), z = cz + static_cast<int>(std::lround(std::sin(angle + turn) * r));
                set(x, h, z, "polished_blackstone");
                set(cx, h, cz, h % 4 == 0 ? "sea_lantern" : "quartz_pillar[axis=y]");
            }
            // Struts tie the strands to the column.
            if (h % 4 == 0) {
                const int reach = static_cast<int>(r);
                for (int i = -reach; i <= reach; ++i) {
                    if (i != 0) {
                        set(cx + i, h, cz, "polished_blackstone");
                        set(cx, h, cz + i, "polished_blackstone");
                    }
                }
            }
        }
        for (int z = area.z0 + 3; z <= area.z1 - 3; z += 8) {
            for (int x = area.x0 + 3; x <= area.x1 - 3; x += 8) {
                if (std::hypot(x - cx, z - cz) > 14) {
                    planted_tree(x, z, Tree::cherry);
                    set(x + 2, 1, z, "smooth_quartz_stairs[facing=west,half=bottom]");
                }
            }
        }
    }

    void park(const Area& area) {
        const int cx = (area.x0 + area.x1) / 2, cz = (area.z0 + area.z1) / 2;
        const Mix path = w_.mix({{"gravel", 3}, {"dirt_path", 1}});
        const BlockId water = w_.id("water[level=0]"), sand = w_.id("sand"), grass = w_.id("grass_block[snowy=false]");
        for (int z = area.z0; z <= area.z1; ++z) {
            for (int x = area.x0; x <= area.x1; ++x) {
                const double d = std::hypot((x - cx) * 0.8, z - cz) + 3 * noise2(9, x / 6.0, z / 6.0);
                const bool walk = std::abs((x - cx) - (z - cz)) <= 1 || std::abs((x - cx) + (z - cz)) <= 1 || (d > 13.5 && d < 16);
                if (d < 10) {
                    set(x, 0, z, water);
                    set(x, -1, z, sand);
                } else if (walk) {
                    set(x, 0, z, path);
                } else {
                    set(x, 0, z, grass);
                    const double roll = unit_at(31, w_.x0() + x, 0, w_.z0() + z);
                    if (roll < 0.25) {
                        set(x, 1, z, roll < 0.03 ? "poppy" : roll < 0.06 ? "oxeye_daisy" : "short_grass");
                    }
                }
            }
        }
        for (int z = area.z0 + 3; z < area.z1 - 2; z += 7) {
            for (int x = area.x0 + 3; x < area.x1 - 2; x += 7) {
                const int tx = x + rng_.pick(0, 2), tz = z + rng_.pick(0, 2);
                if (get(tx, 0, tz) == grass && std::hypot(tx - cx, tz - cz) > 16 && rng_.chance(0.75)) {
                    set(tx, 1, tz, air);
                    planted_tree(tx, tz, rng_.chance(0.6) ? Tree::oak : Tree::birch);
                }
            }
        }
    }

    void car_park(const Area& area) {
        pave(area, asphalt_);
        for (int z = area.z0 + 3; z <= area.z1 - 6; z += 14) {
            for (int x = area.x0 + 3; x <= area.x1 - 3; x += 4) {
                for (int i = 0; i < 5; ++i) {
                    set(x, 0, z + i, "white_concrete");
                }
            }
        }
        // A way in from the street.
        for (int i = 0; i <= 3; ++i) {
            for (int side = -2; side <= 2; ++side) {
                set((area.x0 + area.x1) / 2 + side, 0, area.z1 + i, asphalt_);
            }
        }
    }

    void fuel_station(const Area& area) {
        pave(area, asphalt_);
        const int cx = (area.x0 + area.x1) / 2, cz = (area.z0 + area.z1) / 2 + 6;
        for (int z = cz - 7; z <= cz + 7; ++z) {
            for (int x = cx - 14; x <= cx + 14; ++x) {
                const bool rim = std::abs(x - cx) == 14 || std::abs(z - cz) == 7;
                set(x, 6, z, rim ? "red_concrete" : "white_concrete");
                if (!rim && x % 5 == 0 && z % 5 == 0) {
                    set(x, 6, z, "sea_lantern");
                }
            }
        }
        for (const int x : {cx - 9, cx, cx + 9}) {
            for (int z = cz - 3; z <= cz + 3; ++z) {
                set(x, 0, z, "smooth_stone");
                if (std::abs(z - cz) == 3) {
                    for (int h = 1; h <= 5; ++h) {
                        set(x, h, z, "iron_block");
                    }
                } else if (std::abs(z - cz) == 1) {
                    set(x, 1, z, "red_concrete");
                    set(x, 2, z, "black_stained_glass");
                }
            }
        }
        raise({cx - 12, area.z0 + 3, cx + 12, area.z0 + 14}, 1, Inside::shop, true, Dir::south, Outline::box);
    }

    void stadium(const Area& area) {
        const int cx = (area.x0 + area.x1) / 2, cz = (area.z0 + area.z1) / 2;
        const double rx = area.width() / 2.0 - 1, rz = area.depth() / 2.0 - 1;
        const BlockId seat_a = w_.id("blue_concrete"), seat_b = w_.id("white_concrete"), outer = w_.id("light_gray_concrete");
        for (int z = area.z0; z <= area.z1; ++z) {
            for (int x = area.x0; x <= area.x1; ++x) {
                const double d = std::pow(std::pow(std::abs(x - cx) / rx, 3) + std::pow(std::abs(z - cz) / rz, 3), 1 / 3.0);
                const bool gate = std::abs(x - cx) <= 2;
                if (d > 1) {
                    set(x, 0, z, pavement_);
                } else if (d > 0.62) {
                    const int rise = 1 + static_cast<int>((d - 0.62) / 0.38 * 12);
                    for (int h = 0; h <= rise; ++h) {
                        if (gate && h >= 1 && h <= 4) {
                            set(x, h, z, air);
                        } else {
                            set(x, h, z, h == rise ? ((x + z) / 6 % 2 == 0 ? seat_a : seat_b) : outer);
                        }
                    }
                    if (gate && rise <= 4) {
                        set(x, 0, z, pavement_);
                    }
                } else {
                    const bool line = z == cz || std::abs(std::hypot(x - cx, z - cz) - 5) < 0.5 || std::abs(d - 0.58) < 0.015;
                    set(x, 0, z, line ? "white_concrete" : (z / 4) % 2 == 0 ? "lime_concrete" : "green_concrete");
                }
            }
        }
        for (const int sx : {-1, 1}) {
            for (const int sz : {-1, 1}) {
                const int x = cx + sx * (area.width() / 2 - 3), z = cz + sz * (area.depth() / 2 - 3);
                for (int h = 1; h <= 24; ++h) {
                    set(x, h, z, "iron_block");
                }
                for (int a = -1; a <= 1; ++a) {
                    set(x + a, 25, z, "sea_lantern");
                    set(x + a, 26, z, "sea_lantern");
                }
            }
        }
    }

    void suburb(const Area& area) {
        // Two rows of four plots, back to back.
        const int plot = area.width() / 4;
        for (int i = 0; i < 4; ++i) {
            const int x0 = area.x0 + i * plot;
            const int middle = (area.z0 + area.z1) / 2;
            villa({x0, area.z0, x0 + plot - 1, middle}, Dir::north);
            villa({x0, middle + 1, x0 + plot - 1, area.z1}, Dir::south);
        }
    }

    void villa(const Area& plot, Dir front) {
        static constexpr std::array kWalls{"white_concrete", "light_gray_concrete", "smooth_sandstone", "bricks", "calcite"};
        static constexpr std::array kAccents{"stripped_spruce_wood", "stripped_oak_wood", "gray_concrete", "dark_oak_planks"};
        const BlockId wall = w_.id(rng_.of(kWalls)), accent = w_.id(rng_.of(kAccents)), glass = w_.id("light_blue_stained_glass"), floor = w_.id("oak_planks");
        const bool north = front == Dir::north;
        // Plot coordinates: u from its west side, v from the street inwards.
        const auto at = [&](int u, int h, int v, auto what) { set(plot.x0 + u, h, north ? plot.z0 + v : plot.z1 - v, what); };
        const Dir in = opposite(front);
        const int width = plot.width();
        const int hx1 = width - 2, hv0 = 6, hv1 = 15, storeys = rng_.chance(0.65) ? 2 : 1;
        const int garage = 4;
        for (int s = 0; s < storeys; ++s) {
            const int u0 = s == 0 ? 1 : 1 + garage;
            const int base = s * kStoreyHeight;
            for (int v = hv0 - s; v <= hv1; ++v) {
                for (int u = u0; u <= hx1; ++u) {
                    const bool rim = u == u0 || u == hx1 || v == hv0 - s || v == hv1;
                    at(u, base, v, rim ? accent : floor);
                    for (int h = 1; h < kStoreyHeight; ++h) {
                        const bool opening = rim && h >= 1 + (v == hv1 ? 0 : 1) && h <= 3 && ((v == hv0 - s || v == hv1) ? u > u0 + 1 && u < hx1 - 0 && (u - u0) % 4 != 0 : v % 3 != 0 && v != hv0 - s && v != hv1);
                        at(u, base + h, v, !rim ? air : opening ? glass : wall);
                    }
                    at(u, base + kStoreyHeight, v, rim ? accent : w_.id("smooth_quartz"));
                }
            }
        }
        const int roof = storeys * kStoreyHeight;
        for (int v = hv0 - storeys; v <= hv1 + 1; ++v) {
            for (int u = storeys == 2 ? garage : 0; u <= hx1 + 1; ++u) {
                const bool rim = v == hv0 - storeys || v == hv1 + 1 || u == (storeys == 2 ? garage : 0) || u == hx1 + 1;
                at(u, roof + (rim ? 0 : 1), v, rim ? w_.id("smooth_stone_slab[type=top]") : (u + v) % 3 != 0 && v > hv0 + 2 ? w_.id("deepslate_tile_slab[type=bottom]") : w_.id("smooth_stone_slab[type=bottom]"));
            }
        }
        // Garage door, front door, the stair up, a drive, and a garden behind.
        for (int u = 2; u < 1 + garage - 1; ++u) {
            for (int h = 1; h <= 3; ++h) {
                at(u, h, hv0, "iron_block");
            }
        }
        const int door = garage + 3;
        for (int h = 1; h <= 2; ++h) {
            at(door, h, hv0, std::format("spruce_door[facing={},half={},hinge=left,open=false,powered=false]", name_of(in), h == 1 ? "lower" : "upper"));
        }
        at(door, 3, hv0, wall);
        if (storeys == 2) {
            for (int i = 0; i < kStoreyHeight; ++i) {
                at(garage + 2 + i, 1 + i, hv1 - 1, "oak_stairs[facing=east,half=bottom]");
                for (int h = 2; h <= 4; ++h) {
                    at(garage + 2 + i, i + h, hv1 - 1, air);
                }
            }
            at(garage + 3, kStoreyHeight + 1, hv0 + 1, "red_bed[facing=east,part=foot]");
            at(garage + 4, kStoreyHeight + 1, hv0 + 1, "red_bed[facing=east,part=head]");
            at(hx1 - 1, kStoreyHeight + 1, hv0 + 3, "bookshelf");
        }
        at(hx1 - 1, 1, hv0 + 2, "smoker[facing=west]");
        at(hx1 - 1, 1, hv0 + 3, "crafting_table");
        at(garage + 2, 1, hv0 + 4, "quartz_stairs[facing=west,half=bottom]");
        at(garage + 2, 1, hv0 + 5, "quartz_stairs[facing=west,half=bottom]");
        at(garage + 4, 3, hv0 + 4, "lantern[hanging=true]");
        for (int v = 0; v < hv0; ++v) {
            for (int u = 1; u <= garage - 0; ++u) {
                at(u, 0, v, "light_gray_concrete");
            }
            at(door, 0, v, "smooth_stone");
        }
        for (int u = garage + 1; u < width; ++u) {
            if (u != door) {
                at(u, 1, 0, "azalea_leaves[persistent=true]");
            }
        }
        const int back = plot.depth() - 1;
        for (int v = hv1 + 2; v <= back; ++v) {
            at(0, 1, v, "birch_fence");
            at(width - 1, 1, v, "birch_fence");
        }
        for (int u = 0; u < width; ++u) {
            at(u, 1, back, "birch_fence");
        }
        if (rng_.chance(0.5)) {
            for (int v = hv1 + 3; v <= back - 2; ++v) {
                for (int u = 3; u <= width - 4; ++u) {
                    const bool rim = v == hv1 + 3 || v == back - 2 || u == 3 || u == width - 4;
                    at(u, 0, v, rim ? "smooth_quartz" : "water[level=0]");
                }
            }
        } else {
            const int v = hv1 + 5;
            planted_tree(plot.x0 + width / 2, north ? plot.z0 + v : plot.z1 - v, Tree::oak);
        }
    }

    void outskirts() {
        for (int gz = 4; gz < region_size - 6; gz += 8) {
            for (int gx = 4; gx < region_size - 6; gx += 8) {
                const int x = gx + rng_.pick(0, 4), z = gz + rng_.pick(0, 4);
                const bool outside = x < kFirst - 10 || x > kLast + 10 || z < kFirst - 10 || z > kLast + 10;
                const Street ns = street_at(x, z), ew = street_at(z, x);
                if (outside && std::abs(ns.off) > (ns.boulevard ? 20 : 10) && std::abs(ew.off) > (ew.boulevard ? 20 : 10) && rng_.chance(0.5) &&
                    atlas_.climate(site_.x, site_.z) != Climate::dry) {
                    planted_tree(x, z, rng_.chance(0.6) ? Tree::oak : Tree::birch);
                }
            }
        }
    }

    void street_furniture() {
        for (int line = kFirst; line <= kLast; line += kBlock) {
            const bool boulevard = line == kMiddle;
            const int kerb = boulevard ? kBoulevardKerb - 1 : kLanes + 1;
            for (int along = kFirst + 20; along < kLast; along += 11) {
                const int from_crossing = std::abs((along + kBlock / 2) / kBlock * kBlock - along);
                if (from_crossing < 18) {
                    continue;
                }
                for (const int side : {-1, 1}) {
                    for (const bool ns : {true, false}) {
                        const int x = ns ? line + side * kerb : along, z = ns ? along : line + side * kerb;
                        if (metro::at_bus_stop(buses_, w_.x0() + x, w_.z0() + z)) {
                            continue;
                        }
                        if (along / 11 % 2 == 0) {
                            lamp(x, z, ns ? (side > 0 ? Dir::west : Dir::east) : (side > 0 ? Dir::north : Dir::south));
                        } else if (boulevard || along / 11 % 4 == 1) {
                            planted_tree(ns ? line + side * (kerb + 1) : x, ns ? z : line + side * (kerb + 1), Tree::birch);
                        } else {
                            set(x, 1, z, along % 3 == 0 ? "red_concrete" : "cauldron");  // hydrant or bin
                        }
                    }
                }
            }
            // Traffic lights at each corner.
            for (int cross = kFirst; cross <= kLast; cross += kBlock) {
                const int a = (boulevard ? kBoulevard : kLanes) + 1, b = (cross == kMiddle ? kBoulevard : kLanes) + 1;
                for (const int sx : {-1, 1}) {
                    for (const int sz : {-1, 1}) {
                        const int x = line + sx * a, z = cross + sz * b;
                        set(x, 1, z, "polished_deepslate_wall");
                        set(x, 2, z, "iron_bars");
                        set(x, 3, z, "iron_bars");
                        const bool go = (sx > 0) == (sz > 0);
                        set(x, 4, z, go ? "lime_concrete" : "black_concrete");
                        set(x, 5, z, "black_concrete");
                        set(x, 6, z, go ? "black_concrete" : "red_concrete");
                    }
                }
            }
        }
    }

    void lamp(int x, int z, Dir over) {
        if (get(x, 1, z) != air) {
            return;
        }
        set(x, 1, z, "polished_deepslate_wall");
        for (int h = 2; h <= 6; ++h) {
            set(x, h, z, "iron_bars");
        }
        set(x, 7, z, "smooth_stone_slab[type=bottom]");
        set(x + dx(over), 7, z + dz(over), "smooth_stone_slab[type=bottom]");
        set(x + dx(over), 6, z + dz(over), "sea_lantern");
    }

    World& w_;
    const Atlas& atlas_;
    CitySite site_;
    int y_;
    metro::BusPlan buses_ = metro::bus_plan(site_);
    Rng rng_;
    Mix asphalt_, pavement_;
    std::vector<TowerLook> looks_;
    std::size_t next_look_ = 0;
};

}  // namespace

void generate_metro(World& world, const Atlas& atlas) { Metro(world, atlas).build(); }
