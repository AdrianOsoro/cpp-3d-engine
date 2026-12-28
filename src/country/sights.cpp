// What stands at the end of the tracks and footpaths: farms, a windmill, a viewpoint, a camp and a ruin.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/site.hpp"
#include "detail/nature.hpp"

namespace {

// Plots here look along the track, from its end onwards.
void viewpoint(const Plot& p) {
    World& w = p.world();
    const Mix deck = w.mix({{"spruce_planks", 4}, {"stripped_spruce_wood", 1}});
    for (int u = -2; u <= 7; ++u) {
        for (int v = -4; v <= 4; ++v) {
            if (u >= 5 && std::abs(v) == 4) {
                continue;
            }
            const bool edge = u == 7 || std::abs(v) == 4 || (u >= 5 && std::abs(v) == 3);
            p.put(u, 1, v, deck);
            for (int h = 2; h <= 4; ++h) {
                p.put(u, h, v, air);
            }
            if (edge && !(u == -2 && std::abs(v) < 2)) {
                p.put(u, 2, v, "spruce_fence");
            }
            if (edge || (u % 4 == 0 && v % 4 == 0)) {
                for (int h = 0; h > -14 && p.get(u, h, v) == air; --h) {
                    p.put(u, h, v, "spruce_log[axis=y]");
                }
            }
        }
    }
    for (int v = -1; v <= 1; ++v) {
        p.put(-3, 1, v, p.facing("spruce_stairs", Way::ahead, "half=bottom"));
        p.put(-2, 2, v, air);
    }
    bench(p.at(2, 1, -1));
    // A telescope on its stand, and a board with the names of the hills.
    p.put(6, 2, 0, "polished_deepslate_wall");
    p.put(6, 3, 0, "waxed_copper_block");
    p.put(6, 2, -2, "spruce_fence");
    p.put(6, 3, -2, "lectern[facing=north,has_book=true,powered=false]");
    // A cairn and a flag mark the top.
    p.box(-1, 2, 3, -1, 3, 3, "mossy_cobblestone");
    p.put(-1, 4, 3, "cobblestone_wall");
    p.box(5, 2, 2, 5, 8, 2, "spruce_fence");
    p.box(5, 7, 3, 5, 8, 4, "red_wool");
}

void campsite(const Plot& p, Rng& rng) {
    static constexpr std::array kCloth{"orange", "lime", "light_blue", "red", "yellow"};
    p.put(0, 1, 0, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
    for (int u = -1; u <= 1; ++u) {
        for (int v = -1; v <= 1; ++v) {
            p.put(u, 0, v, "cobblestone");
        }
    }
    for (const auto& [u, v, along] : {std::tuple{-3, 0, Way::right}, std::tuple{3, 0, Way::right}, std::tuple{0, 3, Way::ahead}}) {
        for (int i = -1; i <= 1; ++i) {
            const bool ahead = along == Way::ahead;
            p.put(u + (ahead ? i : 0), 1, v + (ahead ? 0 : i), p.axis("stripped_spruce_log", along));
        }
    }
    // Ridge tents round the fire, open towards it.
    for (int i = 0; i < 3; ++i) {
        const std::string cloth = std::format("{}_wool", kCloth[static_cast<std::size_t>(rng.pick(0, 4))]);
        const Plot tent = p.at(i == 0 ? 6 : 0, 0, i == 0 ? 0 : i == 1 ? -6 : 7, i == 0 ? Way::ahead : i == 1 ? Way::left : Way::right);
        for (int u = 0; u <= 4; ++u) {
            tent.put(u, 1, -2, cloth);
            tent.put(u, 1, 2, cloth);
            tent.put(u, 2, -1, cloth);
            tent.put(u, 2, 1, cloth);
            tent.put(u, 3, 0, cloth);
            tent.put(u, 1, 0, u == 2 ? tent.facing("white_bed", Way::ahead, "occupied=false,part=foot") : u == 3 ? tent.facing("white_bed", Way::ahead, "occupied=false,part=head") : std::string("air"));
            tent.put(u, 0, 0, "coarse_dirt");
        }
        tent.put(4, 1, 1, cloth);
        tent.put(4, 1, -1, cloth);
        tent.put(4, 2, 0, cloth);
        tent.put(1, 1, 1, "barrel[facing=up,open=false]");
    }
    picnic_table(p.at(-7, 0, 4));
    p.put(-5, 1, -5, "water_cauldron[level=3]");
    p.box(-6, 1, -5, -6, 2, -5, p.axis("oak_log", Way::right));
}

// The stump of a round keep, its walls broken at different heights, with bushes growing in.
void ruin(const Plot& p, std::uint64_t seed) {
    World& w = p.world();
    const Mix stone = w.mix({{"mossy_stone_bricks", 3}, {"cracked_stone_bricks", 3}, {"stone_bricks", 2}, {"mossy_cobblestone", 3}, {"cobblestone", 2}});
    constexpr int kRadius = 7;
    for (int u = -kRadius; u <= kRadius; ++u) {
        for (int v = -kRadius; v <= kRadius; ++v) {
            const double d = std::hypot(u, v);
            if (d > kRadius + 0.3) {
                continue;
            }
            p.put(u, 0, v, d < kRadius - 1.5 && unit_at(seed, u, 0, v) < 0.4 ? Mix(w.id("grass_block[snowy=false]")) : stone);
            if (d > kRadius - 1.6) {
                const double angle = std::atan2(v, u);
                // Tall on one side and fallen on the other.
                const double tall = 7.5 + 6.5 * std::cos(angle - 0.8) + 3 * (noise2(seed, angle * 2.2 + 9, 3) - 0.5);
                const bool door = u < 0 && std::abs(v) <= 1;
                for (int h = 1; h <= static_cast<int>(tall); ++h) {
                    const bool window = h >= 6 && h <= 7 && std::abs(std::fmod(angle + 6.4, 0.9) - 0.45) < 0.09;
                    if ((door && h <= 3) || window) {
                        continue;
                    }
                    p.put(u, h, v, stone);
                }
            } else {
                const double roll = unit_at(seed, u, 1, v);
                if (roll < 0.07) {
                    p.put(u, 1, v, "cobblestone");
                } else if (roll < 0.14) {
                    p.put(u, 1, v, "mossy_cobblestone_slab[type=bottom]");
                } else if (roll < 0.2) {
                    p.put(u, 1, v, "azalea_leaves[persistent=true]");
                }
            }
        }
    }
    // What is left of a stair and of the upper floor.
    for (int i = 0; i < 5; ++i) {
        p.box(1 + i, 1, 4, 1 + i, 1 + i, 4, stone);
    }
    for (int v = -4; v <= 3; ++v) {
        if (v % 3 != 0) {
            p.put(5, 5, v, "spruce_planks");
            p.put(4, 5, v, "spruce_slab[type=top]");
        }
    }
    // A fallen column outside.
    for (int i = 0; i < 5; ++i) {
        p.put(-10, 1, 3 + i, p.axis("polished_basalt", Way::right));
    }
    p.put(0, 1, 0, "chest[facing=north,type=single,waterlogged=false]");
}

// A red barn with a hay loft, a silo, a tractor and bales.
void farmstead(const Plot& p, Rng& rng) {
    World& w = p.world();
    static constexpr std::array kPaint{"red_terracotta", "brown_terracotta", "spruce_planks"};
    const std::string_view paint = rng.of(kPaint);
    const Mix wall = w.mix({{paint, 5}, {"stripped_dark_oak_wood", 1}}), yard = w.mix({{"coarse_dirt", 3}, {"gravel", 2}, {"packed_mud", 2}});
    p.box(0, 0, -14, 4, 0, 13, yard);
    constexpr int kLong = 17, kHalf = 6, kWall = 6;
    const Plot barn = p.at(5, 0, -5);
    for (int u = 0; u < kLong; ++u) {
        for (int v = -kHalf; v <= kHalf; ++v) {
            const bool end = u == 0 || u == kLong - 1, side = std::abs(v) == kHalf;
            const bool post = (end && v % 6 == 0) || (side && u % 4 == 0);
            barn.put(u, 0, v, end || side ? "cobblestone" : "packed_mud");
            for (int h = 1; h <= kWall; ++h) {
                const bool window = side && u % 4 == 2 && h == 4;
                barn.put(u, h, v, h == 1 && (end || side) ? Mix(w.id("cobblestone")) : post ? Mix(w.id("white_terracotta")) : end || side ? (window ? Mix(w.id("glass_pane")) : wall) : Mix(air));
            }
        }
    }
    // A roof that bends: steep below, shallow above.
    int h = kWall;
    for (int v = kHalf + 1; v >= 0; --v) {
        const int rise = v > kHalf - 2 ? 2 : 1;
        for (int u = -1; u <= kLong; ++u) {
            for (const int side : {-1, 1}) {
                for (int k = 0; k < rise; ++k) {
                    barn.put(u, h + k, side * v, k + 1 < rise ? std::string("dark_oak_planks") : barn.facing("dark_oak_stairs", side > 0 ? Way::left : Way::right, "half=bottom"));
                }
            }
            if (u == 0 || u == kLong - 1) {
                for (int inner = -v + 1; inner <= v - 1; ++inner) {
                    for (int k = 0; k < rise; ++k) {
                        barn.put(u, h + k, inner, inner == 0 ? Mix(w.id("white_terracotta")) : wall);
                    }
                }
            }
        }
        h += rise;
    }
    for (int u = -1; u <= kLong; ++u) {
        barn.put(u, h, 0, "dark_oak_slab[type=bottom]");
    }
    // Big doors with white crosses, open; a hatch for hay above.
    for (int v = -2; v <= 2; ++v) {
        for (int k = 1; k <= 4; ++k) {
            barn.put(0, k, v, air);
        }
        barn.put(0, 5, v, "white_terracotta");
    }
    for (const int side : {-1, 1}) {
        for (int k = 1; k <= 4; ++k) {
            for (int a = 3; a <= 5; ++a) {
                barn.put(-1, k, side * a, (k + a) % 3 == 0 ? "white_terracotta" : "red_terracotta");
            }
        }
    }
    barn.box(0, 8, -1, 0, 9, 1, "spruce_planks");
    barn.put(-1, 11, 0, "spruce_fence");
    // Stalls on one side, hay on the other, a loft at the back.
    for (int u = 3; u < kLong - 2; u += 4) {
        barn.box(u, 1, 3, u, 1, 5, "oak_fence");
        barn.put(u + 2, 1, 5, "water_cauldron[level=3]");
        barn.put(u + 1, 0, 4, "hay_block[axis=y]");
        barn.box(u, 1, -5, u + 1, rng.pick(1, 3), -4, "hay_block[axis=y]");
        barn.put(u, 5, 0, "lantern[hanging=true]");
        barn.box(u, 6, -5, u, 6, 5, barn.axis("stripped_spruce_log", Way::right));
    }
    barn.box(kLong - 5, 6, -5, kLong - 2, 6, 5, "spruce_planks");
    barn.box(kLong - 4, 7, -4, kLong - 3, 8, 3, "hay_block[axis=y]");
    for (int k = 1; k <= 6; ++k) {
        barn.put(kLong - 2, k, -1, barn.facing("ladder", Way::back, "waterlogged=false"));
    }
    // The silo.
    const Plot silo = p.at(10, 0, 8);
    for (int u = -3; u <= 3; ++u) {
        for (int v = -3; v <= 3; ++v) {
            const double d = std::hypot(u, v);
            for (int k = 0; k <= 15; ++k) {
                if (d < 3.4 && (d > 2.3 || k == 0)) {
                    silo.put(u, k, v, k % 5 == 4 ? "light_gray_concrete" : "white_concrete");
                }
            }
            for (int k = 0; k < 4; ++k) {
                if (d < 3.6 - k) {
                    silo.put(u, 16 + k, v, "light_gray_concrete");
                }
            }
        }
    }
    // A tractor.
    const Plot tractor = p.at(1, 0, 6, Way::right);
    tractor.box(0, 1, 0, 1, 2, 0, "black_concrete");
    tractor.box(0, 1, 2, 1, 2, 2, "black_concrete");
    tractor.put(4, 1, 0, "black_concrete");
    tractor.put(4, 1, 2, "black_concrete");
    tractor.box(0, 2, 1, 4, 2, 1, "green_concrete");
    tractor.put(1, 3, 1, "black_stained_glass");
    tractor.put(1, 4, 1, "green_concrete");
    tractor.put(4, 3, 1, "iron_bars");
    for (int i = 0; i < 5; ++i) {
        p.put(rng.pick(14, 22), 1, rng.pick(4, 12), p.axis("hay_block", i % 2 == 0 ? Way::ahead : Way::right));
    }
    for (int v = 3; v <= 13; ++v) {
        p.put(23, 1, v, "oak_fence");
    }
    for (int u = 14; u <= 23; ++u) {
        p.put(u, 1, 13, "oak_fence");
    }
}

// A round stone mill with four sails.
void windmill(const Plot& p, Rng& rng) {
    World& w = p.world();
    const Mix stone = w.mix({{"cobblestone", 4}, {"stone_bricks", 2}, {"mossy_cobblestone", 1}}), plaster = w.mix({{"white_terracotta", 4}, {"calcite", 2}, {"mushroom_stem", 1}});
    const Plot mill = p.at(8, 0, 0);
    constexpr int kHigh = 19;
    for (int h = 0; h <= kHigh; ++h) {
        const double r = 5.6 - h * 0.12;
        for (int u = -6; u <= 6; ++u) {
            for (int v = -6; v <= 6; ++v) {
                const double d = std::hypot(u, v);
                if (d > r) {
                    continue;
                }
                const bool wall = d > r - 1.25, floor = h % 6 == 0;
                const bool window = wall && h % 6 >= 3 && h % 6 <= 4 && (u == 0 || v == 0) && h > 6;
                mill.put(u, h, v, window ? Mix(w.id("glass_pane")) : wall ? (h < 5 ? stone : plaster) : floor ? Mix(w.id("spruce_planks")) : Mix(air));
            }
        }
    }
    // A gallery round it and a cap of shingles.
    for (int u = -8; u <= 8; ++u) {
        for (int v = -8; v <= 8; ++v) {
            const double d = std::hypot(u, v);
            if (d > 5 && d <= 7.4) {
                mill.put(u, 6, v, d > 5.2 ? "spruce_slab[type=top]" : "spruce_planks");
                if (d > 6.5) {
                    mill.put(u, 7, v, "spruce_fence");
                }
            }
            for (int i = 0; i < 6; ++i) {
                if (d <= 4.6 * std::sqrt(1 - (i / 6.0) * (i / 6.0))) {
                    mill.put(u, kHigh + 1 + i, v, i == 0 ? "dark_oak_planks" : "deepslate_tiles");
                }
            }
        }
    }
    // Floors, a stair hole with ladders, and the millstones.
    for (int h = 1; h < kHigh; ++h) {
        mill.put(3, h, 0, mill.facing("ladder", Way::back, "waterlogged=false"));
        mill.put(4, h, 0, "spruce_planks");
    }
    mill.box(-1, 1, -1, 0, 1, 1, "smooth_stone");
    mill.box(-1, 2, 0, 0, 2, 0, "smooth_stone_slab[type=bottom]");
    mill.box(0, 3, 0, 0, 5, 0, "stripped_oak_log[axis=y]");
    mill.box(-2, 7, -2, -1, 8, -2, "barrel[facing=up,open=false]");
    mill.put(0, 13, 2, "hay_block[axis=y]");
    for (const int h : {5, 11, 17}) {
        mill.put(-1, h, 2, "lantern[hanging=true]");
    }
    mill.box(-6, 1, 0, -4, 2, 0, "air");
    mill.put(-5, 1, 0, mill.facing("spruce_door", Way::ahead, "half=lower,hinge=left,open=false,powered=false"));
    mill.put(-5, 2, 0, mill.facing("spruce_door", Way::ahead, "half=upper,hinge=left,open=false,powered=false"));
    // The sails face the track, turned a little.
    const int hub = kHigh - 1;
    mill.box(-7, hub, 0, -3, hub, 0, mill.axis("stripped_spruce_log", Way::ahead));
    const double turn_by = rng.range(0.2, 1.3);
    for (int arm = 0; arm < 4; ++arm) {
        const double angle = turn_by + arm * std::numbers::pi / 2;
        for (double r = 1; r <= 12; r += 0.4) {
            const auto at = [&](double off, std::string_view block) {
                const double v = std::cos(angle) * r - std::sin(angle) * off, h = std::sin(angle) * r + std::cos(angle) * off;
                mill.put(-7, hub + static_cast<int>(std::lround(h)), static_cast<int>(std::lround(v)), block);
            };
            if (r > 3) {
                at(1, "white_wool");
                at(1.8, static_cast<int>(r) % 3 == 0 ? "spruce_planks" : "white_wool");
            }
            at(0, "dark_oak_planks");
        }
    }
    for (int i = 0; i < 4; ++i) {
        p.put(rng.pick(1, 3), 1, rng.pick(3, 7), "hay_block[axis=y]");
    }
}

}  // namespace

void plan_sights(Site& site) {
    for (const Sight& sight : site.atlas.sights(site.region_x(), site.region_z())) {
        const double ox = -sight.from_x, oz = -sight.from_z;
        const Dir ahead = std::abs(ox) > std::abs(oz) ? (ox > 0 ? Dir::east : Dir::west) : (oz > 0 ? Dir::south : Dir::north);
        const Plot end(site.world, static_cast<int>(std::floor(sight.x)), static_cast<int>(sight.height), static_cast<int>(std::floor(sight.z)), ahead);
        Rng rng(hash_at(stream_seed(site.atlas.seed(), "sights"), end.x(0, 0), 0, end.z(0, 0)));
        const std::uint64_t own = rng.bits();
        // Each kind's ground, counted from a point a few blocks past the track's end.
        struct Ground {
            int u0, v0, u1, v1, slope;
        };
        Plot plot = end.at(3, 0, 0);
        Ground g{};
        switch (sight.kind) {
            case SightKind::viewpoint: g = {-1, -5, 8, 5, 12}; break;
            case SightKind::campsite: plot = end.at(10, 0, 0); g = {-9, -12, 12, 13, 6}; break;
            case SightKind::ruin: plot = end.at(11, 0, 0); g = {-8, -8, 8, 8, 9}; break;
            case SightKind::farmstead: g = {0, -14, 24, 14, 9}; break;
            case SightKind::windmill: g = {0, -9, 17, 9, 9}; break;
        }
        if (!site.is_free(plot, g.u0, g.v0, g.u1, g.v1, g.slope, 0)) {
            continue;
        }
        if (sight.kind == SightKind::viewpoint) {
            // It stands on posts over the slope, so the ground stays; nothing grows through it.
            for (int v = g.v0; v <= g.v1; ++v) {
                for (int u = g.u0; u <= g.u1; ++u) {
                    site.used(plot.x(u, v) - site.world.x0(), plot.z(u, v) - site.world.z0()) = 1;
                    float& h = site.height(plot.x(u, v) - site.world.x0(), plot.z(u, v) - site.world.z0());
                    h = std::min(h, static_cast<float>(plot.y()));
                }
            }
        } else {
            site.level(plot, g.u0, g.v0, g.u1, g.v1, 0.8);
        }
        site.later.push_back([plot, own, kind = sight.kind] {
            Rng dice(own);
            switch (kind) {
                case SightKind::viewpoint: viewpoint(plot); break;
                case SightKind::campsite: campsite(plot, dice); break;
                case SightKind::ruin: ruin(plot, own); break;
                case SightKind::farmstead: farmstead(plot, dice); break;
                case SightKind::windmill: windmill(plot, dice); break;
            }
        });
    }
}
