#include "country/wild.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/relief.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kTreeSpacing = 6;
constexpr int kEdge = 6;  // trees keep this far from the border, so none is cut in half
constexpr double kSavannaFrom = 0.545;

// A bare trunk that forks once or twice under flat, wide crowns.
void grow_acacia(World& w, int x, int y, int z, Rng rng) {
    const BlockId log = w.id("acacia_log[axis=y]"), leaves = w.id("acacia_leaves[persistent=true]");
    const int fork = rng.pick(2, 4), arms = rng.pick(1, 3);
    for (int k = 0; k <= fork; ++k) {
        w.set(x, y + k, z, log);
    }
    const double turn_by = rng.range(0, 2 * std::numbers::pi);
    for (int i = 0; i < arms; ++i) {
        const double angle = turn_by + i * 2 * std::numbers::pi / arms;
        const int reach = rng.pick(1, 3), up = fork + rng.pick(2, 4);
        int px = x, pz = z;
        for (int k = fork; k <= up; ++k) {
            const double t = static_cast<double>(k - fork) / (up - fork);
            px = x + static_cast<int>(std::lround(std::cos(angle) * reach * t));
            pz = z + static_cast<int>(std::lround(std::sin(angle) * reach * t));
            w.set(px, y + k, pz, log);
        }
        const double r = rng.range(2.4, 3.3);
        for (int layer = 0; layer <= 1; ++layer) {
            for (int oz = -4; oz <= 4; ++oz) {
                for (int ox = -4; ox <= 4; ++ox) {
                    if (std::hypot(ox, oz) < (layer == 0 ? r : r - 1.6)) {
                        w.set_if_air(px + ox, y + up + layer, pz + oz, leaves);
                    }
                }
            }
        }
    }
}

void grow_snag(World& w, int x, int y, int z, Rng rng) {
    const int tall = rng.pick(3, 6);
    for (int k = 0; k < tall; ++k) {
        w.set(x, y + k, z, w.id("stripped_oak_log[axis=y]"));
    }
    const Dir d = static_cast<Dir>(rng.pick(0, 3));
    w.set_if_air(x + dx(d), y + tall - 2, z + dz(d), w.id(dx(d) != 0 ? "stripped_oak_log[axis=x]" : "stripped_oak_log[axis=z]"));
}

}  // namespace

void grow_palm(World& w, int x, int y, int z, Rng rng) {
    const BlockId log = w.id("jungle_log[axis=y]"), leaves = w.id("jungle_leaves[persistent=true]");
    const int tall = rng.pick(6, 11);
    const double angle = rng.range(0, 2 * std::numbers::pi), lean = rng.range(0.5, 3.2);
    int px = x, pz = z;
    for (int k = 0; k < tall; ++k) {
        // The trunk leaves the ground at a slant and straightens towards the light.
        const double t = std::sin(0.5 * std::numbers::pi * k / tall);
        px = x + static_cast<int>(std::lround(std::cos(angle) * lean * t));
        pz = z + static_cast<int>(std::lround(std::sin(angle) * lean * t));
        w.set(px, y + k, pz, log);
    }
    const int top = y + tall;
    w.set_if_air(px, top, pz, leaves);
    // Fronds arch up and out, then hang. Straight ones are longer than slanting ones, so the crown stays open between them.
    for (int oz = -1; oz <= 1; ++oz) {
        for (int ox = -1; ox <= 1; ++ox) {
            if (ox == 0 && oz == 0) {
                continue;
            }
            const bool slanting = ox != 0 && oz != 0;
            const int reach = slanting ? 3 : rng.pick(4, 5), droop = rng.pick(1, 2);
            for (int s = 1; s <= reach; ++s) {
                const int down = s == reach ? droop : s == reach - 1 ? 1 : 0;
                const int fy = top + 1 - down - (slanting ? 1 : 0);
                w.set_if_air(px + ox * s, fy, pz + oz * s, leaves);
                if (s == reach - 1 || (s == reach && droop == 2)) {
                    w.set_if_air(px + ox * s, fy + 1, pz + oz * s, leaves);  // joins the hanging part to the frond
                }
            }
        }
    }
}

std::vector<Oasis> dig_oases(const World& world, const Atlas& atlas, const Weather& weather, Map<float>& height, const FreeColumn& is_free) {
    std::vector<Oasis> found;
    Rng rng(hash_at(stream_seed(atlas.seed(), "oases"), world.x0(), 0, world.z0()));
    constexpr int kTries = 60, kMost = 3, kRim = 12;
    for (int i = 0; i < kTries && found.size() < kMost; ++i) {
        const Oasis pool{rng.pick(40, region_size - 41), rng.pick(40, region_size - 41), rng.pick(7, 12), 0};
        const int all = pool.radius + kRim;
        double low = 1e9, high = -1e9, sum = 0;
        int count = 0;
        bool good = weather.warmth(pool.x, pool.z) > kDryFrom + 0.012;
        for (int oz = -all; oz <= all && good; oz += 3) {
            for (int ox = -all; ox <= all && good; ox += 3) {
                const double h = height(pool.x + ox, pool.z + oz);
                low = std::min(low, h);
                high = std::max(high, h);
                sum += h;
                ++count;
                good = is_free(pool.x + ox, pool.z + oz);
            }
        }
        const bool apart = std::ranges::none_of(found, [&](const Oasis& o) { return std::hypot(o.x - pool.x, o.z - pool.z) < 90; });
        if (!good || !apart || low < sea_level + 4 || high - low > 9) {
            continue;
        }
        Oasis made = pool;
        made.y = static_cast<int>(sum / count);
        for (int oz = -all; oz <= all; ++oz) {
            for (int ox = -all; ox <= all; ++ox) {
                const double edge = std::hypot(ox, oz) + 5 * (noise2(atlas.seed() ^ 0x31, (pool.x + ox) / 7.0, (pool.z + oz) / 7.0) - 0.5) - pool.radius;
                float& h = height(pool.x + ox, pool.z + oz);
                const double level = made.y + 0.5 - (edge < 0 ? std::min(4.0, 1 - edge * 0.7) : 0);
                h = static_cast<float>(lerp(h, level, smoothstep(kRim - 2.6, 7.6, edge)));
            }
        }
        found.push_back(made);
    }
    return found;
}

void fill_oases(World& w, const std::vector<Oasis>& oases, std::uint64_t seed) {
    const BlockId water = w.id("water[level=0]"), grass = w.id("grass_block[snowy=false]"), mud = w.id("mud"), clay = w.id("clay"), lily = w.id("lily_pad");
    const BlockId cane = w.id("sugar_cane[age=0]"), seagrass = w.id("seagrass"), short_grass = w.id("short_grass"), fern = w.id("fern"), dirt = w.id("dirt");
    for (const Oasis& pool : oases) {
        const int all = pool.radius + 11;
        Rng rng(hash_at(seed, pool.x, 3, pool.z));
        for (int oz = -all; oz <= all; ++oz) {
            for (int ox = -all; ox <= all; ++ox) {
                const int x = w.x0() + pool.x + ox, z = w.z0() + pool.z + oz;
                int y = pool.y;
                while (y > pool.y - 6 && w.get(x, y, z) == air) {
                    --y;
                }
                const double roll = unit_at(seed, x, 7, z), out = std::hypot(ox, oz) - pool.radius;
                if (y < pool.y && out < 5) {
                    w.set(x, y, z, roll < 0.5 ? mud : clay);
                    for (int k = y + 1; k <= pool.y; ++k) {
                        w.set(x, k, z, water);
                    }
                    if (roll < 0.3 && pool.y - y >= 2) {
                        w.set(x, y + 1, z, seagrass);
                    } else if (roll > 0.93) {
                        w.set(x, pool.y + 1, z, lily);
                    }
                } else if (y == pool.y && w.get(x, y + 1, z) == air && roll < smoothstep(8, 2, out)) {
                    // Green where the roots reach the water, thinning out into the sand.
                    w.set(x, y, z, grass);
                    w.set(x, y - 1, z, dirt);
                    if (roll < 0.35) {
                        w.set(x, y + 1, z, roll < 0.1 ? fern : short_grass);
                    }
                }
            }
        }
        for (int oz = -all; oz <= all; ++oz) {
            for (int ox = -all; ox <= all; ++ox) {
                const int x = w.x0() + pool.x + ox, z = w.z0() + pool.z + oz;
                bool bank = false;
                for (const Dir d : all_dirs) {
                    bank |= w.get(x + dx(d), pool.y, z + dz(d)) == water;
                }
                if (bank && w.get(x, pool.y, z) == grass && rng.chance(0.3)) {
                    for (int k = 1; k <= 2 + rng.pick(0, 1); ++k) {
                        w.set(x, pool.y + k, z, cane);
                    }
                }
            }
        }
        const int palms = rng.pick(7, 12);
        for (int i = 0; i < palms; ++i) {
            const double angle = (i + rng.range(0, 0.7)) * 2 * std::numbers::pi / palms, away = pool.radius + rng.range(3, 7.5);
            const int x = w.x0() + pool.x + static_cast<int>(std::lround(std::cos(angle) * away)), z = w.z0() + pool.z + static_cast<int>(std::lround(std::sin(angle) * away));
            const BlockId above = w.get(x, pool.y + 1, z), below = w.get(x, pool.y, z);
            if (below != water && below != air && above != cane) {
                w.set(x, pool.y, z, dirt);
                grow_palm(w, x, pool.y + 1, z, Rng(rng.bits()));
            }
        }
    }
}

void grow_wild(World& w, const Atlas& atlas, const Weather& weather, const Map<float>& height, const Map<unsigned char>& used, const FreeColumn& is_free, Rng rng) {
    const std::uint64_t noise = stream_seed(atlas.seed(), "country green");
    const BlockId grass_block = w.id("grass_block[snowy=false]"), podzol = w.id("podzol[snowy=false]"), moss = w.id("moss_block"), coarse = w.id("coarse_dirt");
    const BlockId sand = w.id("sand"), red_sand = w.id("red_sand"), cactus = w.id("cactus[age=0]"), dead_bush = w.id("dead_bush");
    const BlockId grass = w.id("short_grass"), fern = w.id("fern"), dry_short = w.id("short_dry_grass"), dry_tall = w.id("tall_dry_grass");
    const BlockId berries = w.id("sweet_berry_bush[age=3]"), bush = w.id("bush");
    static constexpr std::array kFlowers{"poppy", "dandelion", "cornflower", "oxeye_daisy", "azure_bluet", "allium", "pink_tulip", "red_tulip"};
    const auto fertile = [&](BlockId id) { return id == grass_block || id == podzol || id == moss || id == coarse; };
    for (int gz = 0; gz < region_size; gz += kTreeSpacing) {
        for (int gx = 0; gx < region_size; gx += kTreeSpacing) {
            const int x = gx + rng.pick(0, kTreeSpacing - 1), z = gz + rng.pick(0, kTreeSpacing - 1);
            const double roll = rng.unit();
            Rng own(rng.bits());
            if (x < kEdge || z < kEdge || x >= region_size - kEdge || z >= region_size - kEdge || !is_free(x, z)) {
                continue;
            }
            const int wx = w.x0() + x, wz = w.z0() + z, y = static_cast<int>(height(x, z));
            const BlockId under = w.get(wx, y, wz);
            if (w.get(wx, y + 1, wz) != air || w.get(wx, y + 7, wz) != air) {
                continue;
            }
            const double warm = weather.rough(x, z), wood = smoothstep(0.4, 0.62, fbm2(noise, wx / 85.0, wz / 85.0, 3));
            if (y > sea_level && y < 70 && under == sand && warm > 0.5) {
                // Palms stand in loose groups at the back of warm beaches.
                const double grove = smoothstep(0.5, 0.7, noise2(noise ^ 4, wx / 26.0, wz / 26.0)) * smoothstep(0.5, 0.57, warm);
                if (y > sea_level + 1 && roll < 0.75 * grove) {
                    grow_palm(w, wx, y + 1, wz, own);
                    continue;
                }
            }
            if (warm > kDryFrom) {
                if ((under == sand || under == red_sand) && roll < 0.1) {
                    bool clear = true;
                    const int tall = own.pick(1, 4);
                    for (const Dir d : all_dirs) {
                        for (int k = 1; k <= tall; ++k) {
                            clear &= w.get(wx + dx(d), y + k, wz + dz(d)) == air;  // it breaks if anything touches it
                        }
                    }
                    for (int k = 1; k <= tall && clear; ++k) {
                        w.set(wx, y + k, wz, cactus);
                    }
                } else if (roll > 0.985) {
                    grow_snag(w, wx, y + 1, wz, own);
                }
                continue;
            }
            if (!fertile(under)) {
                continue;
            }
            if (warm > kSavannaFrom) {
                if (roll < 0.1 + 0.25 * wood) {
                    grow_acacia(w, wx, y + 1, wz, own);
                }
                continue;
            }
            const double high = smoothstep(100, 150, y);
            const bool cold = warm < kColdFrom + 0.05 * own.unit() || own.chance(high);
            if (roll < wood * (cold ? 0.97 : 0.9) + (cold ? 0.07 : 0.03)) {
                const Tree kind = cold ? (own.chance(0.6) ? Tree::spruce : Tree::pine) : own.chance(0.62) ? Tree::oak : own.chance(0.96) ? Tree::birch : Tree::cherry;
                grow_tree(w, wx, y + 1, wz, kind, own);
            }
        }
    }
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int wx = w.x0() + x, wz = w.z0() + z, y = static_cast<int>(height(x, z));
            const BlockId under = w.get(wx, y, wz);
            if (used(x, z) != 0 || w.get(wx, y + 1, wz) != air) {
                continue;
            }
            const double roll = unit_at(noise, wx, y, wz), warm = weather.rough(x, z);
            bool pricked = false;  // a cactus breaks when anything stands beside it
            for (const Dir d : all_dirs) {
                pricked |= warm > kSavannaFrom && w.get(wx + dx(d), y + 1, wz + dz(d)) == cactus;
            }
            if (pricked) {
                continue;
            }
            if (fertile(under)) {
                if (warm < kColdFrom + 0.012) {
                    if (roll < 0.05) {
                        w.set(wx, y + 1, wz, fern);
                    } else if (roll > 0.997) {
                        w.set(wx, y + 1, wz, berries);
                    }
                } else if (warm > kSavannaFrom) {
                    if (roll < 0.42) {
                        w.set(wx, y + 1, wz, roll < 0.18 ? dry_tall : roll < 0.34 ? dry_short : grass);
                    } else if (roll > 0.995) {
                        w.set(wx, y + 1, wz, bush);
                    }
                } else if (roll < 0.26) {
                    w.set(wx, y + 1, wz, grass);
                } else if (roll < 0.26 + 0.07 * noise2(noise ^ 1, wx / 11.0, wz / 11.0) && under != coarse) {
                    const auto kind = static_cast<std::size_t>(noise2(noise ^ 2, wx / 17.0, wz / 17.0) * 16) % kFlowers.size();
                    w.set(wx, y + 1, wz, w.id(kFlowers[kind]));
                }
            } else if ((under == sand || under == red_sand) && warm > kDryFrom && y > sea_level + 2 && roll < 0.035) {
                w.set(wx, y + 1, wz, roll < 0.012 ? dead_bush : roll < 0.026 ? dry_short : dry_tall);
            }
        }
    }
}
