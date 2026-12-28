#include <algorithm>
#include <cmath>
#include <numbers>

#include "country/nature.hpp"

namespace nature {

Strata::Strata(World& world, std::uint64_t seed)
    : seed_(stream_seed(seed, "strata")),
      rocks_{world.mix({{"stone", 6}, {"andesite", 2}, {"cobblestone", 1}}),
             world.mix({{"andesite", 6}, {"stone", 2}, {"polished_andesite", 0.3}}),
             world.mix({{"stone", 5}, {"tuff", 2}, {"cobblestone", 1}}),
             world.mix({{"tuff", 5}, {"deepslate", 2}, {"andesite", 1}}),
             world.mix({{"stone", 5}, {"mossy_cobblestone", 1}, {"andesite", 2}}),
             world.mix({{"diorite", 3}, {"andesite", 3}, {"stone", 3}})} {}

double Strata::layer(int x, int y, int z) const {
    // Tilted beds of rock, a few blocks thick, that rise and dip slowly.
    return y / 5.0 + x * 0.013 - z * 0.009 + 4.5 * noise2(seed_, x / 70.0, z / 70.0) + 0.35 * (unit_at(seed_, x, y, z) - 0.5);
}

BlockId Strata::at(int x, int y, int z) const {
    const auto bed = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::floor(layer(x, y, z))));
    return rocks_[mix_bits(bed ^ seed_) % rocks_.size()].at(x, y, z);
}

double Strata::softness(int x, int y, int z) const {
    const auto bed = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::floor(layer(x, y, z))));
    const double soft = static_cast<double>(mix_bits(bed ^ seed_ ^ 0x5f) % 1000) / 1000;
    return 0.6 * soft + 0.4 * noise3(seed_ ^ 7, x / 7.0, y / 5.0, z / 7.0);
}

namespace {

class Mason {
public:
    Mason(Wild& wild, const Strata& strata) : g_(wild), w_(wild.world), strata_(strata), noise_(stream_seed(wild.atlas.seed(), "crags")) {}

    void build() {
        undercut();
        scree();
        volcano();
        boulders();
        arches();
    }

private:
    int lowest_beside(int x, int z) const {
        int lowest = g_.top(x, z);
        for (const Dir d : all_dirs) {
            if (g_.inside(x + dx(d), z + dz(d))) {
                lowest = std::min(lowest, g_.top(x + dx(d), z + dz(d)));
            }
        }
        return lowest;
    }

    // Soft layers have worn back under hard ones, which leaves ledges and overhangs in every cliff.
    void undercut() {
        constexpr int kCliff = 5, kRoof = 3;
        for (int z = 1; z < region_size - 1; ++z) {
            for (int x = 1; x < region_size - 1; ++x) {
                const int y1 = g_.top(x, z), low = lowest_beside(x, z);
                if (y1 - low < kCliff || g_.used(x, z) || g_.climate(x, z) == Climate::dry || g_.road_distance(x, z) < 5 || g_.waters.out(x, z) < 3) {
                    continue;
                }
                const int gx = g_.wx(x), gz = g_.wz(z);
                for (int y = low + 1; y <= y1 - kRoof; ++y) {
                    if (strata_.softness(gx, y, gz) > 0.6) {
                        w_.set(gx, y, gz, air);
                    }
                }
            }
        }
    }

    // Broken stone below the cliffs.
    void scree() {
        const Mix rubble = w_.mix({{"gravel", 3}, {"cobblestone", 3}, {"andesite", 2}, {"stone", 2}, {"mossy_cobblestone", 1}, {"coarse_dirt", 1}});
        const BlockId slab = w_.id("cobblestone_slab[type=bottom]"), grey_slab = w_.id("andesite_slab[type=bottom]");
        constexpr int kReach = 6;
        for (int z = kReach; z < region_size - kReach; ++z) {
            for (int x = kReach; x < region_size - kReach; ++x) {
                const int y = g_.top(x, z);
                if (y <= sea_level + 2 || g_.used(x, z) || g_.climate(x, z) == Climate::dry || g_.road_distance(x, z) < 2 || g_.waters.out(x, z) < 2) {
                    continue;
                }
                int cliff = 0;
                for (const auto& [ox, oz] : {std::pair{2, 0}, {-2, 0}, {0, 2}, {0, -2}, {kReach, 0}, {-kReach, 0}, {0, kReach}, {0, -kReach}, {3, 3}, {-3, 3}, {3, -3}, {-3, -3}}) {
                    const double far = std::hypot(ox, oz);
                    cliff += g_.top(x + ox, z + oz) - y > 4 + far * 1.3 ? 1 : 0;
                }
                const int gx = g_.wx(x), gz = g_.wz(z);
                if (cliff == 0 || noise2(noise_ ^ 1, gx / 6.0, gz / 6.0) + 0.12 * cliff < 0.55) {
                    continue;
                }
                const BlockId stone = rubble.at(gx, y, gz);
                w_.set(gx, y, gz, stone);
                const double roll = unit_at(noise_, gx, 0, gz);
                if (roll < 0.16) {
                    w_.set_if_air(gx, y + 1, gz, roll < 0.05 ? strata_.at(gx, y + 1, gz) : roll < 0.11 ? slab : grey_slab);
                }
            }
        }
    }

    void boulders() {
        constexpr int kEvery = 24;
        for (int cz = 0; cz < region_size / kEvery; ++cz) {
            for (int cx = 0; cx < region_size / kEvery; ++cx) {
                Rng rng(hash_at(noise_ ^ 2, w_.x0() + cx, 0, w_.z0() + cz));
                const int x = cx * kEvery + rng.pick(4, kEvery - 4), z = cz * kEvery + rng.pick(4, kEvery - 4);
                const double size = 1.1 + 3.0 * std::pow(rng.unit(), 2.2);
                const int reach = static_cast<int>(size) + 1;
                if (!g_.inside(x, z, 10) || g_.climate(x, z) == Climate::dry || !g_.is_free(x, z, reach, 4)) {
                    continue;
                }
                const double chance = g_.top(x, z) > 115 ? 0.55 : 0.16;
                if (!rng.chance(chance)) {
                    continue;
                }
                rock(g_.wx(x), g_.top(x, z) + size * 0.35, g_.wz(z), size, rng.bits(), g_.top(x, z) < 150);
                g_.take(x, z, static_cast<int>(size));
                // A smaller one that broke off.
                if (size > 2 && rng.chance(0.7)) {
                    const int ox = x + (rng.chance(0.5) ? 1 : -1) * (reach + 1), oz = z + rng.pick(-2, 2);
                    if (g_.is_free(ox, oz, 1, 4)) {
                        rock(g_.wx(ox), g_.top(ox, oz) + 0.4, g_.wz(oz), size * 0.45, rng.bits(), true);
                        g_.take(ox, oz, 1);
                    }
                }
            }
        }
    }

    void rock(double x, double y, double z, double size, std::uint64_t seed, bool mossy) {
        const Mix stone = w_.mix({{"andesite", 4}, {"stone", 4}, {"cobblestone", 2}, {"mossy_cobblestone", 2}});
        const BlockId moss = w_.id("moss_block"), carpet = w_.id("moss_carpet");
        const int reach = static_cast<int>(size) + 2;
        const auto within = [&](int px, int py, int pz) {
            const double ox = (px - x) / size, oy = (py - y) / (size * 0.8), oz = (pz - z) / (size * 0.9);
            return ox * ox + oy * oy + oz * oz < 0.72 + 0.55 * noise3(seed & 0xffffff, px * 0.45, py * 0.45, pz * 0.45);
        };
        for (int pz = static_cast<int>(z) - reach; pz <= static_cast<int>(z) + reach; ++pz) {
            for (int px = static_cast<int>(x) - reach; px <= static_cast<int>(x) + reach; ++px) {
                const int ground = Wild::inside(px - w_.x0(), pz - w_.z0()) ? g_.top(px - w_.x0(), pz - w_.z0()) : 0;
                for (int py = static_cast<int>(y) + reach; py >= static_cast<int>(y) - reach; --py) {
                    if (!within(px, py, pz)) {
                        continue;
                    }
                    const bool bare = !within(px, py + 1, pz);
                    w_.set(px, py, pz, mossy && bare && unit_at(seed, px, py, pz) < 0.4 ? moss : stone.at(px, py, pz));
                    if (mossy && bare && unit_at(seed, px, py + 1, pz) < 0.15) {
                        w_.set_if_air(px, py + 1, pz, carpet);
                    }
                    // Never hanging in the air on the downhill side.
                    if (!within(px, py - 1, pz)) {
                        for (int k = py - 1; k > ground && k > py - 6; --k) {
                            w_.set(px, k, pz, stone.at(px, k, pz));
                        }
                    }
                }
            }
        }
    }

    // Bridges of rock that wind and rain left standing.
    void arches() {
        constexpr int kEvery = 128, kTries = 30;
        for (int cz = 0; cz < region_size / kEvery; ++cz) {
            for (int cx = 0; cx < region_size / kEvery; ++cx) {
                Rng rng(hash_at(noise_ ^ 3, w_.x0() + cx, 0, w_.z0() + cz));
                if (!rng.chance(0.55)) {
                    continue;
                }
                for (int attempt = 0; attempt < kTries; ++attempt) {
                    const int x = cx * kEvery + rng.pick(0, kEvery - 1), z = cz * kEvery + rng.pick(0, kEvery - 1);
                    const double angle = rng.range(0, std::numbers::pi), half = rng.range(8, 15);
                    const int ax = x + static_cast<int>(std::cos(angle) * half), az = z + static_cast<int>(std::sin(angle) * half);
                    const int bx = x - static_cast<int>(std::cos(angle) * half), bz = z - static_cast<int>(std::sin(angle) * half);
                    if (!g_.inside(x, z, 28) || g_.top(x, z) < (g_.climate(x, z) == Climate::dry ? 76 : 122) || g_.atlas.volcano(g_.wx(x), g_.wz(z)) || !g_.is_free(x, z, 3, 6) ||
                        !g_.is_free(ax, az, 5, 6) || !g_.is_free(bx, bz, 5, 6) || std::abs(g_.top(ax, az) - g_.top(bx, bz)) > 9) {
                        continue;
                    }
                    const int low = std::min(g_.top(ax, az), g_.top(bx, bz));
                    const double rise = half * rng.range(0.75, 1.15);
                    if (g_.top(x, z) > low + rise - 6) {
                        continue;
                    }
                    arch({ax + 0.0, low - 2.0, az + 0.0}, {bx + 0.0, low - 2.0, bz + 0.0}, rise + 2, rng.range(2.0, 3.1), g_.climate(x, z) == Climate::dry);
                    g_.take(ax, az, 5);
                    g_.take(bx, bz, 5);
                    break;
                }
            }
        }
    }

    struct Spot {
        double x, y, z;
    };
    void arch(const Spot& a, const Spot& b, double rise, double thick, bool dry) {
        const std::array bands{w_.id("terracotta"), w_.id("orange_terracotta"), w_.id("red_sandstone"), w_.id("terracotta"), w_.id("brown_terracotta"), w_.id("orange_terracotta")};
        const BlockId grass = w_.id("grass_block[snowy=false]"), snow = w_.id("snow_block");
        constexpr int kSteps = 60;
        std::vector<Vec3> placed;
        for (int i = 0; i <= kSteps; ++i) {
            const double t = static_cast<double>(i) / kSteps, up = std::sin(t * std::numbers::pi);
            const double x = lerp(a.x, b.x, t), z = lerp(a.z, b.z, t), y = lerp(a.y, b.y, t) + rise * std::pow(up, 0.62);
            const double r = thick * (1.55 - 0.6 * up);  // stout feet
            for (int oz = -5; oz <= 5; ++oz) {
                for (int oy = -5; oy <= 5; ++oy) {
                    for (int ox = -5; ox <= 5; ++ox) {
                        const int gx = g_.wx(static_cast<int>(x) + ox), gy = static_cast<int>(y) + oy, gz = g_.wz(static_cast<int>(z) + oz);
                        if (std::hypot(ox, oy * 1.15, oz) < r + 1.7 * (noise3(noise_ ^ 4, gx / 3.6, gy / 3.6, gz / 3.6) - 0.5) && w_.get(gx, gy, gz) == air) {
                            w_.set(gx, gy, gz, dry ? bands[static_cast<std::size_t>(gy / 3) % bands.size()] : strata_.at(gx, gy, gz));
                            placed.push_back({gx, gy, gz});
                        }
                    }
                }
            }
        }
        for (const Vec3& at : placed) {
            if (!dry && w_.get(at.x, at.y + 1, at.z) == air && noise2(noise_ ^ 5, at.x / 5.0, at.z / 5.0) > 0.35) {
                w_.set(at.x, at.y, at.z, at.y > 165 ? snow : grass);
            }
        }
    }

    // Black slopes, old streams of lava, and the lake in the crater.
    void volcano() {
        const auto volcano = g_.atlas.volcano(w_.x0() + region_size / 2.0, w_.z0() + region_size / 2.0);
        if (!volcano) {
            return;
        }
        const Mix slope = w_.mix({{"tuff", 3}, {"basalt[axis=y]", 3}, {"blackstone", 2}, {"andesite", 1}, {"gravel", 1}});
        const Mix ash = w_.mix({{"tuff", 4}, {"coarse_dirt", 3}, {"gravel", 2}, {"andesite", 1}});
        const Mix crust = w_.mix({{"blackstone", 4}, {"basalt[axis=y]", 3}, {"smooth_basalt", 2}, {"magma_block", 1}});
        const Mix crater = w_.mix({{"sulfur", 4}, {"tuff", 3}, {"cinnabar", 1}, {"blackstone", 2}});
        const BlockId lava = w_.id("lava[level=0]"), spike = w_.id("sulfur_spike[thickness=tip,vertical_direction=up]"), black = w_.id("blackstone");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int gx = g_.wx(x), gz = g_.wz(z), y = g_.top(x, z);
                const double r = std::hypot(gx - volcano->x, gz - volcano->z);
                if (r > Volcano::kFoot || g_.used(x, z) || g_.waters.out(x, z) < 2 || g_.road_distance(x, z) < 2 || y <= sea_level) {
                    continue;
                }
                const double p = 0.7 * noise2(noise_ ^ 6, gx / 14.0, gz / 14.0) + 0.3 * unit_at(noise_, gx, 5, gz);
                const double angle = std::atan2(gz - volcano->z, gx - volcano->x);
                const double stream = std::abs(noise2(noise_ ^ 7, std::cos(angle) * 6 + 20, std::sin(angle) * 6 + 20) - 0.5) + 0.05 * (p - 0.5);
                const double barren = smoothstep(Volcano::kFoot * 0.98, Volcano::kFoot * 0.55, r);
                const int low = lowest_beside(x, z);
                const auto cover = [&](const Mix& mix) {
                    for (int k = std::min(low, y - 2); k <= y; ++k) {
                        w_.set(gx, k, gz, mix.at(gx, k, gz));
                    }
                    if (w_.get(gx, y + 1, gz) != air) {
                        w_.set(gx, y + 1, gz, air);
                    }
                };
                if (r < Volcano::kRim * 0.92) {
                    cover(crater);
                    if (y >= volcano->lava && r > Volcano::kPool + 3 && unit_at(noise_, gx, 6, gz) < 0.05) {
                        w_.set(gx, y + 1, gz, spike);
                    }
                } else if (stream < 0.035 * (1.2 - r / Volcano::kFoot)) {
                    cover(crust);
                } else if (p < barren) {
                    cover(barren > 0.8 || p < barren - 0.3 ? slope : ash);
                }
                if (r < Volcano::kPool + 6 && y < volcano->lava) {
                    for (int k = y - 2; k <= y; ++k) {
                        w_.set(gx, k, gz, black);
                    }
                    for (int k = y + 1; k <= volcano->lava; ++k) {
                        w_.set(gx, k, gz, lava);
                    }
                }
                if (r < Volcano::kFoot * 0.62) {
                    g_.used(x, z) = 1;
                }
            }
        }
    }

    Wild& g_;
    World& w_;
    const Strata& strata_;
    std::uint64_t noise_;
};

}  // namespace

void shape_crags(Wild& wild, const Strata& strata) { Mason(wild, strata).build(); }

}  // namespace nature
