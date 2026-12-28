#include "country/relief.hpp"

#include <algorithm>
#include <cmath>

#include "core/noise.hpp"
#include "core/world.hpp"

namespace {

constexpr double kSea = sea_level;
constexpr double kShoreBand = 12;     // heights this close to the sea are stretched into beaches
constexpr double kIslandCell = 330;   // one chance of an island in each square of this size
constexpr double kIslandChance = 0.45;

// Flattens heights near the water, so the same rise takes several times the distance. It gives back what it took
// at the end of the band, which leaves a bank behind the beach.
double flatten(double above) {
    const double t = std::abs(above) / kShoreBand;
    if (t >= 1) {
        return above;
    }
    return std::copysign(kShoreBand * (0.3 * t + 0.7 * t * t * std::sqrt(t)), above);
}

// The top of the island standing at this place, or far below the sea.
double island(std::uint64_t seed, double x, double z) {
    double best = -1000;
    const int cx = static_cast<int>(std::floor(x / kIslandCell)), cz = static_cast<int>(std::floor(z / kIslandCell));
    for (int i = cx - 1; i <= cx + 1; ++i) {
        for (int k = cz - 1; k <= cz + 1; ++k) {
            Rng rng(hash_at(seed ^ 0x15, i, 0, k));
            if (!rng.chance(kIslandChance)) {
                continue;
            }
            const double mx = (i + rng.range(0.2, 0.8)) * kIslandCell, mz = (k + rng.range(0.2, 0.8)) * kIslandCell;
            const double radius = rng.range(22, 62), peak = rng.range(4, 9) + radius * rng.range(0.05, 0.32);
            // Longer one way than the other, and pulled out of shape by noise.
            const double turn = rng.range(0, 3.14), stretch = rng.range(1, 1.7);
            const double ox = x - mx + 50 * (fbm2(seed ^ 0x20, x / 48, z / 48, 2) - 0.5), oz = z - mz + 50 * (fbm2(seed ^ 0x21, x / 48, z / 48, 2) - 0.5);
            const double away = std::hypot(ox * std::cos(turn) + oz * std::sin(turn), (oz * std::cos(turn) - ox * std::sin(turn)) * stretch);
            const double wobble = 0.65 + 0.8 * fbm2(seed ^ 0x16, x / 34, z / 34, 3);
            const double t = away / (radius * wobble);
            // A hill with a flat shelf round it, then the slope down to the sea floor.
            const double top = t < 1 ? kSea + 0.6 + peak * smooth(1 - t) : kSea + 0.6 - (t - 1) * radius * 0.55;
            best = std::max(best, top);
        }
    }
    return best;
}

double mesas(std::uint64_t seed, double x, double z, double height, double dry) {
    const double inland = smoothstep(70, 82, height);
    if (inland <= 0) {
        return height;
    }
    double h = height;
    const double table = fbm2(seed ^ 0x17, x / 105, z / 105, 3);
    h += 20 * smoothstep(0.53, 0.56, table) + 17 * smoothstep(0.6, 0.625, table);
    // Rivers that dried up long ago left canyons.
    const double bed = std::abs(fbm2(seed ^ 0x18, x / 240, z / 240, 3) - 0.5);
    const double cut = 0.55 * smoothstep(0.042, 0.032, bed) + 0.45 * smoothstep(0.02, 0.012, bed);
    h -= cut * std::min(30.0, h - 69);
    // Hard layers stand out as steps on the slopes.
    constexpr double kStep = 7;
    const double part = h / kStep - std::floor(h / kStep);
    const double stepped = kStep * (std::floor(h / kStep) + smoothstep(0.45, 0.95, part));
    h = lerp(h, stepped, 0.7);
    return lerp(height, h, dry * inland);
}

}  // namespace

double sandiness(std::uint64_t seed, double x, double z) { return smoothstep(0.4, 0.53, fbm2(seed ^ 0x19, x / 280, z / 280, 2)); }

double shape_relief(std::uint64_t seed, double x, double z, double height, double warmth, double freedom) {
    if (freedom <= 0) {
        return height;
    }
    double h = height;
    if (const double dry = smoothstep(kDryFrom, kDryFrom + 0.04, warmth); dry > 0) {
        h = mesas(seed, x, z, h, dry);
    }
    if (h < 120) {
        const double sand = sandiness(seed, x, z);
        const double rocky = (1 - sand) * (1 - sand);
        const double near = smoothstep(42, 58, h) * smoothstep(86, 70, h);
        if (near > 0) {
            // Rocky shores break up into coves and headlands; sandy ones only swing gently.
            h += near * (rocky * 17 * (fbm2(seed ^ 0x1a, x / 46, z / 46, 3) - 0.5) + sand * 6 * (fbm2(seed ^ 0x1b, x / 95, z / 95, 2) - 0.5));
        }
        h = lerp(h, kSea + flatten(h - kSea), sand);
        if (sand > 0) {
            const double dune = 1 - std::abs(2 * noise2(seed ^ 0x1c, x / 19, z / 19) - 1);
            h += 4 * sand * dune * dune * smoothstep(64.6, 66.2, h) * smoothstep(74, 69, h);
            // Waves pile the sand up in a line some way out; now and then it stands clear of the water.
            const double line = (h - 59.4) / 1.1;
            h += 4.3 * sand * std::exp(-line * line) * smoothstep(0.42, 0.66, noise2(seed ^ 0x1d, x / 75, z / 75));
        }
        if (rocky > 0) {
            const double tall = 9 + 17 * noise2(seed ^ 0x1e, x / 85, z / 85);
            h += rocky * tall * smoothstep(63.6, 67.5, h) * smoothstep(118, 82, h);
            h -= rocky * 5 * smoothstep(62.8, 60, h);
        }
        if (h < 60) {
            h += 9 * (fbm2(seed ^ 0x1f, x / 44, z / 44, 3) - 0.5) * smoothstep(60, 51, h);
            h = std::max(h, island(seed, x, z));
        }
    }
    return lerp(height, h, freedom);
}
