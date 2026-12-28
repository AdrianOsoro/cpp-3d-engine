// What lies and grows under the sea, and the ice on it.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include "country/relief.hpp"
#include "country/surface.hpp"

namespace {

constexpr double kReefFrom = 0.56;  // the sea is warm enough for coral from here
constexpr int kFullGrown = 25;      // kelp of this age grows no further

class Sea {
public:
    Sea(World& world, const Atlas& atlas, const Weather& weather, const Map<float>& height, const Map<unsigned char>& used)
        : w_(world), weather_(weather), height_(height), used_(used), noise_(stream_seed(atlas.seed(), "sea")), water_(world.id("water[level=0]")) {}

    void run() {
        rocks();
        wreck();
        freeze();
        plant();
    }

private:
    void plant() {
        const BlockId ice = w_.id("ice"), stem = w_.id("kelp_plant"), tip = w_.id("kelp[age=" + std::to_string(kFullGrown) + "]"), seagrass = w_.id("seagrass");
        const BlockId tall_low = w_.id("tall_seagrass[half=lower]"), tall_high = w_.id("tall_seagrass[half=upper]");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                if (used_(x, z) != 0) {
                    continue;
                }
                const int gx = w_.x0() + x, gz = w_.z0() + z;
                const int y = static_cast<int>(height_(x, z)), depth = sea_level - y;
                bool open = depth >= 2;
                for (int k = 1; k <= depth && open; ++k) {
                    open = w_.get(gx, y + k, gz) == water_ || (k == depth && w_.get(gx, y + k, gz) == ice);  // no rock, bridge pillar or wreck here
                }
                if (!open) {
                    continue;
                }
                const double warm = weather_.rough(x, z);
                if (warm > kReefFrom && reef(gx, gz, y, depth)) {
                    continue;
                }
                const double roll = unit_at(noise_, gx, 3, gz);
                const double forest = smoothstep(0.52, 0.66, fbm2(noise_ ^ 2, gx / 42.0, gz / 42.0, 2)) * (warm > kReefFrom ? 0.15 : 1);
                if (depth >= 5 && roll < 0.42 * forest) {
                    const int tall = std::min(depth - 1, 2 + static_cast<int>(depth * (0.35 + 0.6 * unit_at(noise_, gx, 4, gz))));
                    for (int k = 1; k <= tall; ++k) {
                        w_.set(gx, y + k, gz, k == tall ? tip : stem);
                    }
                    continue;
                }
                const double meadow = smoothstep(0.42, 0.62, noise2(noise_ ^ 3, gx / 23.0, gz / 23.0)) * smoothstep(17, 9, depth);
                if (warm > kColdFrom - 0.03 && roll > 1 - 0.55 * meadow - 0.02) {
                    if (depth >= 3 && roll > 1 - 0.16 * meadow) {
                        w_.set(gx, y + 1, gz, tall_low);
                        w_.set(gx, y + 2, gz, tall_high);
                    } else {
                        w_.set(gx, y + 1, gz, seagrass);
                    }
                }
            }
        }
    }

    bool reef(int gx, int gz, int y, int depth) {
        static constexpr std::array kCorals{"tube", "brain", "bubble", "fire", "horn"};
        if (depth < 3 || depth > 19) {
            return false;
        }
        const double patch = fbm2(noise_ ^ 4, gx / 55.0, gz / 55.0, 2);
        if (patch < 0.48) {
            return false;
        }
        const double lumps = noise2(noise_ ^ 5, gx / 5.5, gz / 5.5);
        const int tall = std::min(static_cast<int>(smoothstep(0.48, 0.62, patch) * 6.5 * std::max(0.0, lumps - 0.36)), depth - 2);
        const auto colony = [&](int k) {
            const double pick = noise3(noise_ ^ 6, gx / 4.5, k / 3.0, gz / 4.5) * 7 + 1.25 * unit_at(noise_, gx, 5 + k, gz);
            return std::string(kCorals[static_cast<std::size_t>(pick) % kCorals.size()]);
        };
        // Coral that no water touches dies in the game, so only the top of a mound, which always has water above it, is alive.
        for (int k = 1; k <= tall; ++k) {
            w_.set(gx, y + k, gz, w_.id(k == tall ? colony(k) + "_coral_block" : "dead_" + colony(k) + "_coral_block"));
        }
        const double roll = unit_at(noise_, gx, 9, gz), lush = smoothstep(0.48, 0.58, patch);
        if (roll < 0.34 * lush && depth - tall >= 2) {
            if (roll < 0.29 * lush) {
                w_.set(gx, y + tall + 1, gz, w_.id(colony(tall + 1) + (roll < 0.13 * lush ? "_coral[waterlogged=true]" : "_coral_fan[waterlogged=true]")));
            } else {
                w_.set(gx, y + tall + 1, gz, w_.id("sea_pickle[pickles=" + std::to_string(1 + hash_at(noise_, gx, 8, gz) % 4) + ",waterlogged=true]"));
            }
        }
        return true;
    }

    // Boulders on the bed, and stacks that break the surface.
    void rocks() {
        const Mix stone = w_.mix({{"stone", 4}, {"andesite", 3}, {"cobblestone", 1}, {"mossy_cobblestone", 2}, {"tuff", 1}});
        constexpr int kCell = 19;
        for (int cz = 0; cz + kCell <= region_size; cz += kCell) {
            for (int cx = 0; cx + kCell <= region_size; cx += kCell) {
                Rng rng(hash_at(noise_ ^ 7, w_.x0() + cx, 0, w_.z0() + cz));
                const int x = cx + rng.pick(6, kCell - 6), z = cz + rng.pick(6, kCell - 6);
                const int bed = static_cast<int>(height_(x, z));
                const double field = fbm2(noise_ ^ 8, (w_.x0() + x) / 70.0, (w_.z0() + z) / 70.0, 2);
                if (bed >= sea_level || field < 0.46 || !rng.chance(0.75)) {
                    continue;
                }
                const bool stack = field > 0.6 && sea_level - bed < 13 && rng.chance(0.3);
                const double r = rng.range(1.2, 3.4), up = stack ? sea_level - bed + rng.range(2, 7) : r * rng.range(0.7, 1.3);
                const std::uint64_t rough = rng.bits();
                for (int oz = -4; oz <= 4; ++oz) {
                    for (int ox = -4; ox <= 4; ++ox) {
                        const int px = x + ox, pz = z + oz;
                        if (!Map<int>::inside(px, pz) || used_(px, pz) != 0) {
                            continue;
                        }
                        const int gx = w_.x0() + px, gz = w_.z0() + pz;
                        for (int y = static_cast<int>(height_(px, pz)) + 1; y <= bed + up; ++y) {
                            const double t = std::max(0.0, (y - bed) / up);
                            const double here = r * (stack ? 1.15 - 0.6 * t : std::sqrt(std::max(0.0, 1 - t * t))) + 0.6 * (unit_at(rough, ox, y / 2, oz) - 0.5);
                            const BlockId there = w_.get(gx, y, gz);
                            if (std::hypot(ox, oz) >= here || (there != water_ && there != air)) {
                                break;
                            }
                            w_.set(gx, y, gz, stone.at(gx, y, gz));
                        }
                    }
                }
            }
        }
    }

    // Fast ice along cold shores, broken into floes further out, and a few icebergs in deep water.
    void freeze() {
        const BlockId ice = w_.id("ice"), packed = w_.id("packed_ice");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const double warm = weather_.rough(x, z);
                if (warm > kColdFrom - 0.005 || height_(x, z) >= sea_level) {
                    continue;
                }
                const int gx = w_.x0() + x, gz = w_.z0() + z;
                const double depth = sea_level - height_(x, z);
                const double shelf = smoothstep(9, 3, depth + 5 * (noise2(noise_ ^ 9, gx / 16.0, gz / 16.0) - 0.5));
                const bool drifting = inside_floe(gx / 9.0, gz / 9.0) > 0.13 &&
                                      noise2(noise_ ^ 10, gx / 37.0, gz / 37.0) > 0.45 + 0.02 * depth - 2.5 * (kColdFrom - warm);
                if ((shelf > 0.5 || drifting) && w_.get(gx, sea_level, gz) == water_) {
                    w_.set(gx, sea_level, gz, noise2(noise_ ^ 11, gx / 7.0, gz / 7.0) > 0.62 ? packed : ice);
                }
            }
        }
        Rng rng(hash_at(noise_ ^ 12, w_.x0(), 0, w_.z0()));
        constexpr int kIcebergs = 5;
        for (int i = 0; i < kIcebergs; ++i) {
            const int x = rng.pick(24, region_size - 25), z = rng.pick(24, region_size - 25);
            const double r = rng.range(5, 13), tall = rng.range(5, 15);
            const std::uint64_t rough = rng.bits();
            if (weather_.warmth(x, z) > kColdFrom - 0.02 || height_(x, z) > sea_level - 9 || taken(x, z, 20)) {
                continue;
            }
            const BlockId snow = w_.id("snow_block"), blue = w_.id("blue_ice");
            for (int oz = -18; oz <= 18; ++oz) {
                for (int ox = -18; ox <= 18; ++ox) {
                    const int gx = w_.x0() + x + ox, gz = w_.z0() + z + oz;
                    const double edge = r * (0.6 + 0.8 * fbm2(rough, ox / 7.0 + 50, oz / 7.0 + 50, 2)) - std::hypot(ox, oz);
                    if (edge <= 0) {
                        continue;
                    }
                    const int up = static_cast<int>(tall * smoothstep(0, r * 0.7, edge) * (0.5 + 0.8 * noise2(rough ^ 1, ox / 4.0 + 50, oz / 4.0 + 50)));
                    const int down = static_cast<int>(std::min(9.0, 1 + edge * 1.4));
                    for (int y = sea_level - down; y <= sea_level + up; ++y) {
                        if (y > static_cast<int>(height_(x + ox, z + oz)) + 1) {
                            const bool seam = (y + static_cast<int>(3 * noise2(rough, gx / 6.0, gz / 6.0))) % 6 == 0;
                            w_.set(gx, y, gz, y == sea_level + up ? snow : seam ? blue : packed);
                        }
                    }
                }
            }
        }
    }

    // Floes are the cells round scattered points. 0 on the border between two of them, more towards the middle.
    double inside_floe(double x, double z) const {
        const int ix = static_cast<int>(std::floor(x)), iz = static_cast<int>(std::floor(z));
        double first = 9, second = 9;
        for (int i = ix - 1; i <= ix + 1; ++i) {
            for (int k = iz - 1; k <= iz + 1; ++k) {
                const double d = std::hypot(x - i - unit_at(noise_ ^ 13, i, 0, k), z - k - unit_at(noise_ ^ 13, i, 1, k));
                if (d < first) {
                    second = first;
                    first = d;
                } else {
                    second = std::min(second, d);
                }
            }
        }
        return second - first;
    }

    // Is anything built at or over the sea near here, or does the region end?
    bool taken(int x, int z, int reach) const {
        for (int oz = -reach; oz <= reach; oz += 2) {
            for (int ox = -reach; ox <= reach; ox += 2) {
                const int px = x + ox, pz = z + oz;
                if (!Map<int>::inside(px, pz) || used_(px, pz) != 0) {
                    return true;
                }
                for (int y = sea_level + 1; y < sea_level + 12; ++y) {
                    if (w_.get(w_.x0() + px, y, w_.z0() + pz) != air) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    // The hull of a sailing ship, leaning, broken in two and half sunk in the sand.
    void wreck() {
        Rng rng(hash_at(noise_ ^ 14, w_.x0(), 0, w_.z0()));
        constexpr double kWrecks = 0.55;
        if (!rng.chance(kWrecks)) {
            return;
        }
        for (int attempt = 0; attempt < 30; ++attempt) {
            const int x = rng.pick(30, region_size - 31), z = rng.pick(30, region_size - 31);
            const bool turned = rng.chance(0.5);
            const int bed = static_cast<int>(height_(x, z));
            if (bed > sea_level - 9 || taken(x, z, 20)) {
                continue;
            }
            const Mix planks = w_.mix({{"dark_oak_planks", 4}, {"spruce_planks", 3}, {"stripped_spruce_wood[axis=y]", 1}});
            const BlockId rib = w_.id("dark_oak_log[axis=y]");
            const std::uint64_t holes = rng.bits();
            const double list = rng.range(0.15, 0.4);
            const int break_at = rng.pick(-4, 5);
            constexpr int kHalf = 13;
            for (int i = -kHalf; i <= kHalf; ++i) {
                if (i == break_at || i == break_at + 1) {
                    continue;
                }
                const double t = static_cast<double>(i) / kHalf;
                const double beam = 4.3 * std::sqrt(std::max(0.05, 1 - std::pow(std::abs(t), i > 0 ? 2.2 : 4.0)));
                const int apart = i > break_at ? 3 : 0;  // the bow lies a little to one side
                for (int b = -7; b <= 6; ++b) {
                    for (int h = 0; h <= 6; ++h) {
                        const double from_middle = std::abs(b + list * h), half = beam * (0.45 + 0.55 * std::sqrt(h / 5.0));
                        const int y = bed - 1 + h;
                        if (from_middle > half || (from_middle <= half - 1.1 && h > 0) || y >= sea_level - 1) {
                            continue;
                        }
                        const bool frame = (i + 40) % 4 == 0;
                        if (!frame && noise3(holes, i / 2.6, h / 2.0, b / 2.6) > 0.44 + 0.3 * (1 - h / 6.0)) {
                            continue;
                        }
                        const int u = i, v = b + apart;
                        const int gx = w_.x0() + x + (turned ? v : u), gz = w_.z0() + z + (turned ? u : v);
                        w_.set(gx, y, gz, frame ? rib : planks.at(gx, y, gz));
                    }
                }
            }
            // Her mast lies across the bed beside her.
            const BlockId mast = w_.id(turned ? "spruce_log[axis=x]" : "spruce_log[axis=z]");
            for (int i = 5; i <= 15; ++i) {
                const int px = x + (turned ? i : 2), pz = z + (turned ? 2 : i), y = static_cast<int>(height_(px, pz)) + 1;
                if (y < sea_level - 2) {
                    w_.set(w_.x0() + px, y, w_.z0() + pz, mast);
                }
            }
            return;
        }
    }

    World& w_;
    const Weather& weather_;
    const Map<float>& height_;
    const Map<unsigned char>& used_;
    std::uint64_t noise_;
    BlockId water_;
};

}  // namespace

void furnish_sea(World& world, const Atlas& atlas, const Weather& weather, const Map<float>& height, const Map<unsigned char>& used) {
    Sea(world, atlas, weather, height, used).run();
}
