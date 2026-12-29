// What people have put into the landscape, and lakes that are not like others. Where the map shows no fence, the lines between
// paddocks are invented; what stands on them is what stands there in that part of the country.
#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

#include "real/bush/bush.hpp"
#include "real/bush/growth.hpp"
#include "real/streets.hpp"

namespace real::bush {

// The paddocks lie square to the blocks, as the survey lines of most shires nearly do. Every second line is moved, so that they
// don't meet in one endless grid.
Bush::Paddock Bush::paddock_at(int x, int z) {
    constexpr int kWide = 340, kDeep = 260;
    Paddock p;
    p.z = column(z / static_cast<double>(kDeep));
    const int shift = static_cast<int>(hash_at(0xc01, p.z, 0, 0) % kWide);
    p.x = column((x + shift) / static_cast<double>(kWide));
    const int in_x = x + shift - p.x * kWide, in_z = z - p.z * kDeep;
    p.to_edge = std::min(in_x, in_z);
    p.along_x = in_z <= in_x;
    p.line = p.along_x ? p.z * 4096 + p.x : p.x * 4096 + p.z + 7;
    p.along = p.along_x ? x - (p.x * kWide - shift) : in_z;
    return p;
}

Bush::Border Bush::border_of(const Paddock& p, Landscape landscape) const {
    const double c = unit_at(0xc02, p.line, p.along_x ? 1 : 0, 0);
    if (landscape == Landscape::volcanic_plain) {
        return c < 0.5 ? Border::wall : c < 0.72 ? Border::cypress : Border::none;
    }
    // Windbreaks stand where dairy cows and sheep need them: the wet green south.
    return (landscape == Landscape::foothill_forest || landscape == Landscape::coast_heath || landscape == Landscape::mountain_ash) && c < 0.3 ? Border::cypress : Border::none;
}

// Dry-stone walls of the western plains, waist-high, from the stones that lay on the paddocks. Here and there one has fallen, and
// each has gateways, so nobody is shut in.
void Bush::paddock_walls(World& world) const {
    const BlockId dark = world.id("cobbled_deepslate"), wall = world.id("cobbled_deepslate_wall"), mossy = world.id("mossy_cobblestone_wall"), grey = world.id("cobblestone_wall");
    constexpr int kGate = 45, kOpen = 3;
    constexpr double kFallen = 0.04;
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const Land land = wild(x, z) ? land_at(x, z) : Land::none;
            if ((land != Land::field && land != Land::open) || landscape_of(x, z) != Landscape::volcanic_plain) {
                continue;
            }
            const Paddock p = paddock_at(x, z);
            if (p.to_edge >= 1 || border_of(p, Landscape::volcanic_plain) != Border::wall) {
                continue;
            }
            const int along = static_cast<int>(p.along), piece = along / 5;
            constexpr float kFromRoad = 3;
            if (along % kGate < kOpen || unit_at(0xc03, p.line, piece, 0) < kFallen || s_.beyond_road.at(x, z) < kFromRoad) {
                continue;
            }
            const int y = g_.y_on(x, z);
            const double c = unit_at(0xc04, x, 0, z);
            world.set(x, y, z, c < 0.55 ? wall : c < 0.75 ? grey : c < 0.85 ? mossy : dark);
            world.set(x, y + 1, z, air);
        }
    }
}

// Salt lakes that algae colour pink. Over a bed of pink the water shows it, and the shore is white with salt.
void Bush::pink_lakes(World& world) const {
    constexpr std::string_view kPink[]{"Pink Lake", "Pink Lakes", "Lake Crosbie", "Lake Becking", "Lake Kenyon", "Lake Hardy", "Loch Iel"};
    std::vector<bool> pink;
    for (const Area& area : s_.tile->areas) {
        pink.push_back((area.kind == AreaKind::lake || area.kind == AreaKind::wetland) && std::ranges::contains(kPink, area.name));
    }
    if (std::ranges::find(pink, true) == pink.end()) {
        return;
    }
    const BlockId water = world.id("water[level=0]"), stone = world.id("stone");
    const Mix bed = world.mix({{"pink_concrete", 5}, {"pink_terracotta", 1}, {"pink_wool", 2}}), salt = world.mix({{"calcite", 3}, {"white_concrete", 2}, {"diorite", 1}, {"pink_terracotta", 0.5}});
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const int index = s_.area.at(x, z);
            if (index < 0 || !pink[static_cast<std::size_t>(index)] || g_.cover.at(x, z) != Cover::water) {
                continue;
            }
            constexpr float kSalt = 7;
            const int top = kSea + Ground::floor_half(g_.top.at(x, z));
            const bool dry = s_.from_shore.at(x, z) < kSalt * (0.5 + noise2(0xc05, x / 14.0, z / 14.0));
            for (int y = top - 1; y > world.bottom() && world.get(x, y, z) == water; --y) {
                world.set(x, y, z, stone);
            }
            world.set(x, top - 1, z, dry ? stone : bed.at(x, top - 1, z));
            world.set(x, top, z, dry ? salt.at(x, top, z) : water);
        }
    }
}

// A river comes down a slope in steps that rows of stones hold. At a waterfall of the map the water runs over them instead: a
// source on the crest, below its edge one block that flows out, and under that falling water down to the next pool. The game
// keeps such a fall as it is, for each block is fed by the one above and the pool below takes it up.
void Bush::waterfalls(World& world) const {
    constexpr double kReachOfFall = 60;
    std::vector<Metres> falls;
    for (const Spot& spot : s_.tile->spots) {
        if (spot.detail == "waterfall") {
            falls.push_back(spot.at);
        }
    }
    if (falls.empty()) {
        return;
    }
    const BlockId source = world.id("water[level=0]"), over = world.id("water[level=1]"), falling = world.id("water[level=8]");
    const RockFace face(world, rock_);
    const auto height = [&](int x, int z) { return kSea + Ground::floor_half(g_.top.at(x, z)); };
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            if (g_.cover.at(x, z) != Cover::water || !std::ranges::any_of(falls, [&](const Metres& f) { return std::hypot(x - f.x, z - f.z) < kReachOfFall; })) {
                continue;
            }
            const int own = height(x, z);
            int highest = own, lowest = own;
            for (const Dir d : all_dirs) {
                if (g_.cover.at(x + dx(d), z + dz(d)) == Cover::water) {
                    highest = std::max(highest, height(x + dx(d), z + dz(d)));
                    lowest = std::min(lowest, height(x + dx(d), z + dz(d)));
                }
            }
            for (int y = lowest; lowest < own && y < own; ++y) {
                world.set(x, y, z, face.at(x, y, z));
            }
            world.set(x, own, z, source);
            for (int y = own + 1; y <= highest; ++y) {
                world.set(x, y, z, y == highest ? over : falling);
            }
        }
    }
}

// Poles along the roads and tracks of the high country show the way when snow covers it.
void Bush::snow_poles(World& world) const {
    const BlockId post = world.id("spruce_fence"), band = world.id("acacia_fence");
    constexpr float kEvery = 22, kBeside = 2;
    for (const Course& c : s_.courses) {
        const Sort sort = sort_of(*c.way);
        if (c.storey != 0 || (sort != Sort::road && sort != Sort::lane && sort != Sort::path)) {
            continue;
        }
        int number = 0;
        for (float at = kEvery / 2; at < c.length(); at += kEvery, ++number) {
            const Metres p = c.at(at).at, ahead = c.ahead(at);
            const float side = number % 2 == 0 ? 1.f : -1.f, off = side * (c.half_at(at) + kBeside);
            const int x = column(p.x - ahead.z * off), z = column(p.z + ahead.x * off);
            if (!wild(x, z) || (landscape_of(x, z) != Landscape::snow_gum && landscape_of(x, z) != Landscape::alpine)) {
                continue;
            }
            int y = 0;
            if (!stand_on(world, g_, x, z, y)) {
                continue;
            }
            const int high = sort == Sort::path ? 2 : 3;
            for (int h = 0; h < high; ++h) {
                world.set(x, y + h, z, h == high - 1 ? band : post);
            }
            world.set(x, y - 1, z, world.id("dirt"));
        }
    }
}

// Flat shelves of rock at the water's edge, awash, with pools in them. In the bay they lie at a few well-known points and are of
// the brown sandstone of its cliffs, or of lava in the west; on the ocean coast they lie wherever there is no beach.
void Bush::rock_platforms(World& world) const {
    struct Point {
        Degrees at;
        double reach;
        bool lava;
    };
    constexpr Point kPoints[]{{{-37.9945, 145.0310}, 420, false}, {{-37.9700, 145.0120}, 300, false}, {{-37.9900, 145.0450}, 450, false}, {{-37.8690, 144.8960}, 500, true}, {{-37.8680, 144.9080}, 300, true}};
    constexpr int kHeads = 32000;
    std::vector<std::pair<Metres, const Point*>> near;
    for (const Point& p : kPoints) {
        near.emplace_back(Projection::to_blocks(p.at), &p);
    }
    Field<std::uint8_t> sand(s_.x0, s_.z0, kPad, 0);
    for (int z = sand.z0(); z < sand.z0() + sand.side(); ++z) {
        for (int x = sand.x0(); x < sand.x0() + sand.side(); ++x) {
            const int index = s_.area.at(x, z);
            const AreaKind kind = index < 0 ? AreaKind::grass : s_.tile->areas[static_cast<std::size_t>(index)].kind;
            sand.at(x, z) = kind == AreaKind::beach || kind == AreaKind::sand;
        }
    }
    const Field<float> to_sand = distance_to(sand);
    const RockFace native(world, rock_), lava(world, Rock::basalt);
    const BlockId water = world.id("water[level=0]");
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const int index = s_.area.at(x, z);
            const float shore = s_.from_shore.at(x, z);
            constexpr float kWidest = 20, kFromSand = 12;
            if (g_.cover.at(x, z) != Cover::water || index < 0 || s_.tile->areas[static_cast<std::size_t>(index)].kind != AreaKind::sea || shore > kWidest || to_sand.at(x, z) < kFromSand || in_city(x, z) || steep_coast(x, z)) {
                continue;
            }
            const Point* here = nullptr;
            for (const auto& [at, point] : near) {
                here = std::hypot(x - at.x, z - at.z) < point->reach ? point : here;
            }
            const bool ocean = z > kHeads;
            if (!ocean && here == nullptr) {
                continue;
            }
            const double wide = kWidest * (0.25 + 0.75 * noise2(0xc10, x / 40.0, z / 40.0)) + 5 * (noise2(0xc11, x / 5.0, z / 5.0) - 0.5);
            const bool shelf = here == nullptr ? noise2(0xc12, x / 130.0, z / 130.0) > 0.45 : true;
            if (!shelf || shore > wide) {
                continue;
            }
            const int top = kSea + Ground::floor_half(g_.top.at(x, z));
            const auto stone = [&](int y) { return here != nullptr && here->lava ? lava.at(x, y, z) : native.at(x, y, z); };
            for (int y = top - 1; y > world.bottom() && (world.get(x, y, z) == water || y >= top - 1); --y) {
                world.set(x, y, z, stone(y));
            }
            const bool pool = noise2(0xc13, x / 3.5, z / 3.5) > 0.7;
            world.set(x, top, z, pool ? water : stone(top));
            world.set(x, top + 1, z, air);
        }
    }
}

bool Bush::at_hut(int x, int z) const {
    constexpr double kRoom = 8;
    return std::ranges::any_of(huts_, [&](const Metres& hut) { return std::hypot(x - hut.x, z - hut.z) < kRoom; });
}

// A cattlemen's hut of the high country: walls of split logs, a roof of iron, a chimney of field stones at one end. The map knows
// the place and the name only, so all of them have the one plain form.
void Bush::mountain_huts(World& world) const {
    const BlockId logs = world.id("dark_oak_log[axis=x]"), posts = world.id("dark_oak_log[axis=y]"), floor = world.id("spruce_planks"), rock = world.id("cobblestone"), iron = world.id("light_gray_concrete"),
                  window = world.id("glass_pane"), bench = world.id("spruce_slab[type=bottom,waterlogged=false]"), barrel = world.id("barrel[facing=up,open=false]"), lamp = world.id("lantern[hanging=true,waterlogged=false]"),
                  hearth = world.id("campfire[facing=south,lit=false,signal_fire=false,waterlogged=false]"), low = world.id("spruce_door[facing=north,half=lower,hinge=left,open=false,powered=false]"),
                  high = world.id("spruce_door[facing=north,half=upper,hinge=left,open=false,powered=false]"), step = world.id("cobblestone");
    constexpr int kLong = 4, kDeep = 2, kWall = 3;  // half the length and depth; courses
    for (const Metres& hut : huts_) {
        const int mx = column(hut.x), mz = column(hut.z);
        const auto ground = [&](int x, int z) { return kSea + static_cast<int>(std::lround(s_.land.near(x, z))); };
        int base = -100000;
        for (int z = mz - kDeep; z <= mz + kDeep; ++z) {
            for (int x = mx - kLong; x <= mx + kLong; ++x) {
                base = std::max(base, ground(x, z));
            }
        }
        const auto put = [&](int u, int h, int v, BlockId block) {
            const int x = mx + u, z = mz + v;
            if (x >= world.x0() && z >= world.z0() && x < world.x0() + region_size && z < world.z0() + region_size) {
                world.set(x, base + h, z, block);
            }
        };
        for (int v = -kDeep - 1; v <= kDeep + 1; ++v) {
            for (int u = -kLong - 1; u <= kLong + 1; ++u) {
                const bool inside = std::abs(u) <= kLong && std::abs(v) <= kDeep, end = std::abs(u) == kLong, side = std::abs(v) == kDeep;
                for (int h = 1; h <= kWall + 4; ++h) {
                    put(u, h, v, air);
                }
                if (inside) {
                    for (int y = ground(mx + u, mz + v) - 1; y < base; ++y) {
                        put(u, y - base, v, rock);
                    }
                    put(u, 0, v, floor);
                    for (int h = 1; h <= kWall; ++h) {
                        put(u, h, v, end && side ? posts : end || side ? logs : air);
                    }
                }
                // Iron from the eaves, which stand out by one block, up to the ridge; the gables under it are closed.
                const int rise = kDeep + 1 - std::abs(v);
                put(u, kWall + rise, v, iron);
                for (int h = kWall + 1; inside && end && h < kWall + rise; ++h) {
                    put(u, h, v, logs);
                }
            }
        }
        for (int h = 0; h <= kWall + kDeep + 3; ++h) {
            put(kLong, h, 0, rock);
        }
        put(kLong - 1, 1, 0, hearth);
        put(0, 1, kDeep, low), put(0, 2, kDeep, high);
        put(-2, 2, kDeep, window), put(2, 2, kDeep, window), put(-2, 2, -kDeep, window), put(2, 2, -kDeep, window);
        put(-kLong + 1, 1, -1, bench), put(-kLong + 1, 1, 0, bench), put(-kLong + 1, 1, 1, barrel);
        put(0, kWall, 0, lamp);
        put(0, kWall + 1, 0, logs);
        for (int v = kDeep + 1, y = base; v < kDeep + 7 && y > ground(mx, mz + v); ++v, --y) {
            for (int under = ground(mx, mz + v); under < y; ++under) {
                put(0, under - base, v, step);
            }
            put(0, y - base, v, step);
        }
    }
}

}  // namespace real::bush
