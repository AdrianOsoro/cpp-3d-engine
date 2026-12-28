// Bare rock that stands out of the ground: the pinnacles of Hanging Rock, the tors of Mount Buffalo and Wilsons Promontory, the
// ledges of the Grampians. The map gives the place and the height files its hill, but both are too coarse for single rocks: these
// are of the right kind and size, not surveyed one by one.
#include <algorithm>
#include <cmath>

#include "real/bush/bush.hpp"
#include "real/bush/growth.hpp"

namespace real::bush {

namespace {

// Rounded rocks strewn over squares of `cell` blocks.
struct Heaps {
    int cell = 20;
    std::uint64_t seed = 0;
    double least = 3, most = 6;     // half their width
    double low = 3, high = 8;       // how far they stand out
    double steep = 2;               // 2: a ball; more: upright sides under a rounded top

    double at(int x, int z, double chance) const {
        const int cx = column(x / static_cast<double>(cell)), cz = column(z / static_cast<double>(cell));
        double best = 0;
        for (int j = cz - 1; j <= cz + 1; ++j) {
            for (int i = cx - 1; i <= cx + 1; ++i) {
                Rng rng(hash_at(seed, i, 0, j));
                const double px = (i + rng.range(0.2, 0.8)) * cell, pz = (j + rng.range(0.2, 0.8)) * cell, wide = rng.range(least, most), longer = wide * rng.range(0.75, 1.3), turn = rng.range(0, 3.14), tall = rng.range(low, high);
                if (rng.unit() >= chance) {
                    continue;
                }
                const double dx = x + 0.5 - px, dz = z + 0.5 - pz, u = dx * std::cos(turn) + dz * std::sin(turn), v = dz * std::cos(turn) - dx * std::sin(turn);
                const double off = std::hypot(u / wide, v / longer) + 0.22 * (noise2(seed ^ 5, x / 2.7, z / 2.7) - 0.5);
                if (off < 1) {
                    best = std::max(best, tall * std::pow(1 - std::pow(std::max(0.0, off), steep), 1 / steep));
                }
            }
        }
        return best;
    }
};

struct Spot {
    Metres at;
    double reach;
};
double nearness(const Spot& spot, int x, int z) { return 1 - std::hypot(x - spot.at.x, z - spot.at.z) / spot.reach; }

}  // namespace

int Bush::stone_at(int x, int z, Rock rock) const {
    if (!wild(x, z)) {
        return 0;
    }
    const Land land = land_at(x, z);
    constexpr float kFromHouse = 9, kFromWater = 3;
    if (land == Land::field || land == Land::sand || land == Land::wet || land == Land::pines || house_.at(x, z) < kFromHouse || s_.to_water.at(x, z) < kFromWater) {
        return 0;
    }
    const double high = s_.land.at(x, z);
    double out = 0;
    static const Spot kHanging{Projection::to_blocks({-37.3303, 144.5953}), 190};
    if (const double in = nearness(kHanging, x, z); in > 0) {
        // Upright pillars close together, with passages that one can walk through.
        static constexpr Heaps kPillars{10, 0xd01, 2.6, 4.8, 6, 17, 5};
        out = kPillars.at(x, z, 0.9 * smooth(std::min(1.0, in * 2.2))) * (0.5 + 0.5 * std::min(1.0, in * 2));
    } else if (rock == Rock::granite) {
        // Tors gather on the heights; low down only a boulder lies here and there.
        static constexpr Heaps kTors{27, 0xd02, 4, 10.5, 3, 12, 2.6}, kBoulders{13, 0xd03, 1.6, 4, 1.5, 4.5, 2.2};
        const double gather = noise2(0xd04, x / 90.0, z / 90.0), up = std::clamp((high - 60) / 900, 0.0, 1.0);
        out = std::max(kTors.at(x, z, (0.08 + 0.45 * up) * (0.3 + 1.4 * gather)), kBoulders.at(x, z, (0.1 + 0.25 * up) * 2 * gather));
    } else if (rock == Rock::sandstone && high > kLedges) {
        // Beds of sandstone, tilted to the west, end in ledges that run along the range.
        const double bed = noise2(0xd05, x / 15.0, z / 48.0) * 0.8 + noise2(0xd06, x / 5.0, z / 9.0) * 0.2;
        constexpr double kFrom = 0.57, kStep = 0.055;
        out = bed > kFrom ? 2 * std::ceil((bed - kFrom) / kStep) : 0;
    }
    if (out < 1) {
        return 0;
    }
    // Paths and roads stay free.
    constexpr int kAside = 2;
    for (int oz = -kAside; oz <= kAside; ++oz) {
        for (int ox = -kAside; ox <= kAside; ++ox) {
            const Cover cover = g_.cover.near(x + ox, z + oz);
            if (cover != Cover::green && cover != Cover::water) {
                return 0;
            }
        }
    }
    constexpr double kTallest = 20;
    return static_cast<int>(std::min(out, kTallest));
}

void Bush::rocks(World& world, const RockFace& face) const {
    const BlockId moss = world.id("moss_carpet"), dry = world.id("short_dry_grass"), earth = world.id("coarse_dirt");
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const int high = stone_.at(x, z);
            if (high == 0) {
                continue;
            }
            const int y = kSea + Ground::floor_half(g_.top.at(x, z));
            for (int h = -1; h <= high; ++h) {
                world.set(x, y + h, z, face.at(x, y + h, z));
            }
            world.set(x, y + high + 1, z, air);
            world.set(x, y + high + 2, z, air);
            // A little soil gathers where the rock is broad.
            const bool broad = std::ranges::all_of(all_dirs, [&](Dir d) { return stone_.at(x + dx(d), z + dz(d)) >= high; });
            const double c = unit_at(0xd07, x, 0, z);
            if (broad && c < 0.12) {
                world.set(x, y + high, z, earth);
                world.set(x, y + high + 1, z, dry);
            } else if (broad && c < 0.17) {
                world.set(x, y + high + 1, z, moss);
            }
        }
    }
}

}  // namespace real::bush
