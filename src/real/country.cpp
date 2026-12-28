#include "real/country.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <vector>

#include "core/noise.hpp"
#include "real/landmarks/pieces.hpp"
#include "real/landmarks/towns.hpp"

namespace real::built {

namespace {

constexpr double kSuburbsEnd = 38'000;  // from Flinders Street; Geelong and the towns beyond the last suburbs lie outside
constexpr int kReach = 9;               // how far a building may stick out over its outline

bool one_of(std::string_view text, std::initializer_list<std::string_view> words) {
    return std::ranges::any_of(words, [&](std::string_view w) { return text.contains(w); });
}

using Mixed = std::vector<std::pair<std::string, double>>;

bool is_pub(const Job& j, const std::vector<Unit>& trades) {
    const std::string_view name = j.b.name;
    if (j.b.sort == "pub" || (j.b.sort == "hotel" && !one_of(name, {"Motel", "Motor Inn", "Resort"}))) {
        return true;
    }
    if (one_of(name, {"Motel", "Motor", "Apartments"})) {
        return false;
    }
    const auto pub_name = [](std::string_view text) { return text.ends_with(" Hotel") || text.contains("Hotel ") || text.ends_with(" Inn") || text.ends_with(" Tavern") || text.ends_with(" Pub"); };
    return pub_name(name) || std::ranges::any_of(trades, [&](const Unit& u) { return u.trade == "pub" || pub_name(u.name); });
}

// Built up to the footpath of a street with shops near by.
bool on_main_street(const Job& j, const std::function<bool(int, int)>& sure) {
    constexpr float kFootpath = 6.5F;
    constexpr double kNear = 45;
    constexpr int kLively = 2;
    if (j.door < 0 || !one_of(j.b.sort, {"yes", "retail", "commercial", "office", "shop"})) {
        return false;
    }
    const WallSpot& w = j.shape.walls[static_cast<std::size_t>(j.door)];
    const int x = w.x + dx(w.out), z = w.z + dz(w.out);
    if (j.field.street(x, z) > kFootpath || j.field.lane(x, z)) {
        return false;
    }
    int shops = 0;
    for (const Spot& s : j.tile.spots) {
        const bool trade = s.kind == SpotKind::shop || s.kind == SpotKind::food || s.kind == SpotKind::bank || s.kind == SpotKind::library;
        shops += trade && std::hypot(s.at.x - x, s.at.z - z) < kNear && sure(static_cast<int>(std::floor(s.at.x)), static_cast<int>(std::floor(s.at.z))) ? 1 : 0;
    }
    return shops >= kLively;
}

void main_street(Look& l, Rng& rng) {
    // Red and brown brick, or brick that was painted long ago.
    static const std::array<Mixed, 8> kFronts{{{{"bricks", 5}, {"granite", 1}}, {{"bricks", 1}}, {{"brown_terracotta", 4}, {"mud_bricks", 1}}, {{"white_terracotta", 4}, {"calcite", 1}}, {{"smooth_sandstone", 1}}, {{"white_concrete", 1}}, {{"light_gray_terracotta", 1}}, {{"cut_sandstone", 4}, {"smooth_sandstone", 1}}}};
    static constexpr std::array<const char*, 3> kTrims{"smooth_sandstone", "smooth_quartz", "polished_andesite"};
    l = Look{};
    l.style = Style::victorian;
    l.wall = rng.of(kFronts);
    l.trim = l.trim_family = rng.of(kTrims);
    l.windows = rng.chance(0.3) ? Windows::arched : Windows::sash, l.glass = "gray_stained_glass";
    l.bay = rng.pick(4, 5), l.wide = 2, l.storey = 4.3, l.ground = 5;
    l.cornice = true, l.pilasters = rng.chance(0.4), l.pediment = rng.chance(0.6);
    l.shops = l.veranda = true, l.lace = rng.chance(0.35);
    l.use_ground = Use::shops, l.use_upper = rng.chance(0.4) ? Use::office : Use::flats;
    l.partition = "white_terracotta", l.wood = "spruce", l.floor = "spruce_planks";
    l.roof = "light_gray_concrete";
}

void pub(Job& j, Rng& rng) {
    static const std::array<Mixed, 5> kWalls{{{{"bricks", 5}, {"granite", 1}}, {{"smooth_sandstone", 1}}, {{"white_terracotta", 4}, {"calcite", 1}}, {{"brown_terracotta", 4}, {"mud_bricks", 1}}, {{"white_concrete", 1}}}};
    constexpr int kTwoStoreys = 10;
    Look& l = j.look;
    main_street(l, rng);
    l.wall = rng.of(kWalls);
    l.shops = l.veranda = l.lace = false;  // the balconies of crown_country take their place
    l.pediment = true, l.use_ground = Use::lobby, l.use_upper = Use::hotel;
    if (!j.b.height_measured && j.shape.area > 120) {
        j.high = std::max(j.high, kTwoStoreys);
    }
}

void country_house(Look& l, Rng& rng) {
    static const std::array<Mixed, 8> kBoards{{{{"white_concrete", 1}}, {{"white_concrete", 1}}, {{"birch_planks", 1}}, {{"smooth_sandstone", 1}}, {{"light_gray_concrete", 1}}, {{"pale_oak_planks", 1}}, {{"light_blue_terracotta", 1}}, {{"green_terracotta", 1}}}};
    static constexpr std::array<std::pair<const char*, const char*>, 5> kIron{{{"light_gray_concrete", "light_gray_concrete_slab"}, {"light_gray_concrete", "light_gray_concrete_slab"}, {"gray_concrete", "gray_concrete_slab"}, {"red_terracotta", "granite_slab"}, {"white_concrete", "light_gray_concrete_slab"}}};
    if (rng.chance(0.62)) {
        l.style = Style::weatherboard;
        l.wall = rng.of(kBoards), l.trim = "white_concrete", l.plinth = "stone_bricks";
    }
    if (rng.chance(0.78)) {
        const auto& roof = rng.of(kIron);
        l.roof = roof.first, l.roof_slab = roof.second;
    }
}

// A floor over the footpath on posts, with a rail and a roof of its own; along every wall on a street.
void balconies(Job& j) {
    constexpr int kDeep = 3, kPosts = 5, kHead = 3;
    constexpr float kKerb = 0.5F;
    if (j.floors.size() < 2) {
        return;
    }
    const bool upstairs = j.floors.size() > 2;
    const int floor = j.floors[1], roof = upstairs ? std::min(j.floors[2], floor + 5) : floor;
    const BlockId boards = j.id("spruce_planks"), iron = j.id(slab("light_gray_concrete", true)), lace = j.id("iron_bars"), post = j.id("birch_fence"), rail = j.id("iron_bars"), lantern = j.id("lantern[hanging=true,waterlogged=false]");
    for (const WallSpot& s : j.shape.walls) {
        if (j.shape.faces[static_cast<std::size_t>(s.face)].courtyard || !j.near_region(s.x, s.z, kReach)) {
            continue;
        }
        if (const int street = street_beyond(j, s); street <= kDeep) {
            continue;
        }
        for (int n = 1; n <= kDeep; ++n) {
            const int x = s.x + n * dx(s.out), z = s.z + n * dz(s.out), ground = ground_y(j.tile, x, z) - j.base;
            if (j.field.street(x, z) < kKerb || floor - 1 - ground < kHead) {
                break;
            }
            const bool last = n == kDeep || j.field.street(x + dx(s.out), z + dz(s.out)) < kKerb, posted = last && s.i % kPosts == 0;
            j.jut(x, floor, z, upstairs ? boards : iron);
            if (upstairs) {
                j.jut(x, roof, z, iron);
            }
            if (!last) {
                if (n == 2 && s.i % 6 == 3) {
                    j.jut(x, floor - 1, z, lantern, true);
                }
                continue;
            }
            j.jut(x, floor - 1, z, lace);
            for (int h = ground + 1; posted && h < floor; ++h) {
                j.jut(x, h, z, post, true);
            }
            if (upstairs) {
                j.jut(x, floor + 1, z, rail);
                j.jut(x, roof - 1, z, lace);
                for (int h = floor + 1; posted && h < roof; ++h) {
                    j.jut(x, h, z, post);
                }
            }
        }
    }
}

// The iron roof on posts along the front of an old house.
}  // namespace

void front_verandah(Job& j, float street) {
    constexpr int kHigh = 3, kPosts = 4, kDeep = 2;
    if (j.front < 0 || j.door < 0 || j.deck() <= kHigh) {
        return;
    }
    const BlockId roof = j.id(slab(j.look.roof_slab.substr(0, j.look.roof_slab.size() - 5))), post = j.id("birch_fence");
    const int door = j.shape.walls[static_cast<std::size_t>(j.door)].i;
    for (const WallSpot& s : j.shape.walls) {
        if (s.face != j.front || !j.near_region(s.x, s.z, kReach)) {
            continue;
        }
        for (int n = 1; n <= kDeep; ++n) {
            const int x = s.x + n * dx(s.out), z = s.z + n * dz(s.out), ground = ground_y(j.tile, x, z) - j.base;
            if (j.field.street(x, z) < street || ground > 0 || j.field.owner(x, z) != -1) {
                break;
            }
            j.jut(x, kHigh + 1, z, roof);
            if (n == kDeep && s.i % kPosts == 0 && std::abs(s.i - door) > 1) {
                for (int h = ground + 1; h <= kHigh; ++h) {
                    j.jut(x, h, z, post, true);
                }
            }
        }
    }
}

// Behind its false front a shop has a low roof of corrugated iron.
void iron_roof(Job& j) {
    // Mostly bare iron; paint only on small roofs, since a red or white hall outshines its whole street.
    static constexpr std::array<std::string_view, 9> kIron{"light_gray_concrete", "light_gray_concrete", "gray_concrete", "light_gray_concrete", "light_gray_concrete", "gray_concrete", "white_concrete", "white_concrete", "red_terracotta"};
    constexpr std::size_t kBare = 6;
    constexpr int kSmallRoof = 450;
    constexpr int kFlatEdge = 2, kHighest = 6;  // half blocks
    const std::string_view name = kIron[hash_at(j.seed, 17, 1, 3) % (j.shape.area < kSmallRoof ? kIron.size() : kBare)];
    const BlockId full = j.id(name), half = j.id(slab(name == "red_terracotta" ? "granite" : name == "white_concrete" ? "smooth_quartz" : std::string(name)));
    for (int z = j.shape.z0; z < j.shape.z0 + j.shape.d; ++z) {
        for (int x = j.shape.x0; x < j.shape.x0 + j.shape.w; ++x) {
            const int halves = std::min(kHighest, (j.shape.deep(x, z) - kFlatEdge) * 2 / 3);
            if (!j.mine(x, z) || !j.shape.inner(x, z) || j.field.owner(x, z) != j.index) {
                continue;
            }
            j.world.set(x, j.base + j.deck(), z, full);
            for (int h = 0; h * 2 < halves; ++h) {
                const int y = j.base + j.deck() + 1 + h;
                if (j.world.get(x, y, z) != air) {
                    break;
                }
                j.world.set(x, y, z, h * 2 + 1 < halves ? full : half);
            }
        }
    }
}

namespace {

// Round tanks and silos stand on their outline, a row of them if it is long.
void round_tank(World& w, const Tile& tile, Point c, double radius, int base, int from, int high, std::string_view skin, std::string_view band, bool cone) {
    const BlockId wall = w.id(skin), ring = w.id(band), roof = w.id("light_gray_concrete"), foot = w.id("stone_bricks");
    constexpr int kRing = 6;
    each_column(w, c, radius + 1, [&](int x, int z) {
        const double r = std::hypot(x + 0.5 - c.x, z + 0.5 - c.z);
        if (r > radius) {
            return;
        }
        for (int y = ground_y(tile, x, z); from == 0 && y <= base; ++y) {
            w.set(x, y, z, foot);
        }
        const bool shell = r > radius - 1.1;
        for (int h = from + 1; h <= high; ++h) {
            w.set(x, base + h, z, shell || h == from + 1 || h == high ? (h % kRing == 0 || h == high ? ring : wall) : air);
        }
        for (int h = 1; cone && h <= (radius - r) * 0.6; ++h) {
            w.set(x, base + high + h, z, roof);
        }
    });
}

}  // namespace

bool in_country(double x, double z) { return std::hypot(x, z) > kSuburbsEnd; }

void dress_country(Job& j, const std::vector<Unit>& trades, const std::function<bool(int, int)>& sure) {
    const double x = j.shape.x0 + j.shape.w / 2.0, z = j.shape.z0 + j.shape.d / 2.0;
    constexpr double kTallest = 13;
    constexpr int kSmallest = 40, kLargest = 1500;
    if (!in_country(x, z) || j.lowest > 0 || j.host != -1 || j.b.height > kTallest || j.shape.area < kSmallest) {
        return;
    }
    Rng rng(hash_at(j.seed, 7, 1, 3));
    const Style was = j.look.style;
    if (is_pub(j, trades) && j.shape.area < kLargest) {
        pub(j, rng);
    } else if (j.shape.area < kLargest && (on_main_street(j, sure) || (was == Style::victorian && j.door >= 0))) {
        main_street(j.look, rng);
    } else if (was == Style::big_box && !j.look.shops && on_main_street(j, sure)) {
        j.look.shops = true, j.look.use_ground = Use::hall_shop;  // among shops a hall is one too, though the map does not say so
    } else if (was == Style::weatherboard || was == Style::brick_house) {
        country_house(j.look, rng);
    }
}

bool build_country(Job& j) {
    const std::string_view sort = j.b.sort;
    const bool silo = sort == "silo", tank = sort == "storage_tank", tower = sort == "water_tower";
    if (!silo && !tank && !tower) {
        return false;
    }
    const Frame f = frame_of(j.b.outline);
    const double radius = std::max(1.6, f.half_v);
    if (tower) {
        // A tank on a ring of legs, or on one stem if it is small. The map seldom knows the height.
        constexpr int kUsual = 24;
        const int high = j.b.height_measured ? std::max(j.high, 8) : kUsual, tank_high = std::clamp(static_cast<int>(radius * 1.3), 4, 9);
        const Point c{f.cx, f.cz};
        const BlockId leg = j.id("light_gray_concrete"), beam = j.id("polished_andesite");
        each_column(j.world, c, radius + 1, [&](int x, int z) {
            const double ax = x + 0.5 - c.x, az = z + 0.5 - c.z, r = std::hypot(ax, az), turn = std::atan2(az, ax) * 4 / 3.14159265;
            const bool stem = r < std::max(1.2, radius * 0.28), post = r > radius - 1.6 && r <= radius - 0.4 && std::abs(turn - std::round(turn)) * r * 0.785 < 0.72, tie = r > radius - 1.5 && r <= radius - 0.5;
            for (int h = ground_y(j.tile, x, z) - j.base; h <= high - tank_high; ++h) {
                if (stem || post || (tie && h > 0 && h % 8 == 0)) {
                    j.world.set(x, j.base + h, z, stem || post ? leg : beam);
                }
            }
        });
        round_tank(j.world, j.tile, c, radius, j.base, high - tank_high, high, "white_concrete", "light_gray_concrete", true);
        return true;
    }
    constexpr int kSiloHigh = 26;
    const int high = j.b.height_measured ? std::max(j.high, 3) : silo ? std::clamp(static_cast<int>(radius * 5), 8, kSiloHigh) : std::clamp(static_cast<int>(radius * 1.2), 3, 12);
    const int count = std::max(1, static_cast<int>(std::lround(f.half_u / radius)));
    for (int n = 0; n < count; ++n) {
        const double along = (n - (count - 1) / 2.0) * 2 * f.half_u / count;
        round_tank(j.world, j.tile, {f.x(along, 0), f.z(along, 0)}, radius, j.base, 0, high, silo ? "smooth_stone" : "white_concrete", silo ? "smooth_stone" : "light_gray_concrete", true);
    }
    return true;
}

bool crown_country(Job& j) {
    const double x = j.shape.x0 + j.shape.w / 2.0, z = j.shape.z0 + j.shape.d / 2.0;
    if (!in_country(x, z) || j.lowest > 0 || j.host != -1) {
        return false;
    }
    const Look& l = j.look;
    if (l.style == Style::victorian) {
        iron_roof(j);
        if (l.use_upper == Use::hotel && !l.veranda) {
            balconies(j);
        }
        return true;
    }
    if (l.style == Style::big_box || l.style == Style::warehouse_brick) {
        iron_roof(j);
        crown_store(j);
        return true;
    }
    if ((l.style == Style::weatherboard || l.style == Style::brick_house) && hash_at(j.seed, 11, 1, 3) % 100 < 55) {
        front_verandah(j);
    }
    return false;
}

void pave_towns(World& world, const Tile& tile, const Field& field, const std::vector<Shape>& shops) {
    // No further than both regions of a border build the same houses.
    constexpr int kAround = 8;
    constexpr float kFootpath = 9;  // from the kerb
    const BlockId grass = world.id("grass_block[snowy=false]"), stone = world.id("smooth_stone"), light = world.id("stone"), yard = world.id("gray_concrete"), gravel = world.id("andesite"), dirt = world.id("packed_mud"), rough = world.id("coarse_dirt");
    // By the distance to a wall, not by the box round the house, whose corners stick out when the street runs aslant.
    const auto by_house = [&](int x, int z) {
        constexpr int kTurns = 16, kStep = 2;
        for (int r = 1; r <= kAround; r += kStep) {
            for (int n = 0; n < kTurns; ++n) {
                const double turn = n * 2 * 3.14159265 / kTurns;
                if (field.owner(x + static_cast<int>(std::lround(r * std::cos(turn))), z + static_cast<int>(std::lround(r * std::sin(turn)))) != -1) {
                    return true;
                }
            }
        }
        return false;
    };
    for (const Shape& s : shops) {
        for (int z = std::max(world.z0(), s.z0 - kAround); z < std::min(world.z0() + region_size, s.z0 + s.d + kAround); ++z) {
            for (int x = std::max(world.x0(), s.x0 - kAround); x < std::min(world.x0() + region_size, s.x0 + s.w + kAround); ++x) {
                const int y = ground_y(tile, x, z);
                if (field.owner(x, z) != -1 || world.get(x, y, z) != grass || !by_house(x, z)) {
                    continue;
                }
                const bool front = field.street(x, z) < kFootpath && !field.lane(x, z);
                const bool even = hash_at(3, x, 1, z) % 4 != 0;
                world.set(x, y, z, in_gold_town(x, z) ? (even ? dirt : rough) : front ? (even ? stone : light) : noise3(0x5a1, x * 0.07, 0, z * 0.07) > 0.5 ? gravel : yard);
                if (const std::string_view above = world.state(world.get(x, y + 1, z)); above.contains("grass") || above.contains("fern") || above.contains("bush")) {
                    world.set(x, y + 1, z, air);
                }
            }
        }
    }
}

}  // namespace real::built
