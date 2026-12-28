#include "terrain/peaks.hpp"

#include <algorithm>
#include <cmath>

#include "core/noise.hpp"

namespace nature {

namespace {

constexpr double kSea = 63;
constexpr double kHighest = 250;
constexpr int kRegion = 512;
constexpr int kVolcanoEvery = 6;     // regions
constexpr double kVolcanoReach = Volcano::kFoot + 70;
constexpr double kVolcanoBase = kSea + 9, kVolcanoHeight = 132;
constexpr int kCraterFloor = 134;

double volcano_height(std::uint64_t seed, const Volcano& volcano, double x, double z, double h) {
    const double wx = x + 22 * (noise2(seed ^ 1, x / 40, z / 40) - 0.5), wz = z + 22 * (noise2(seed ^ 2, x / 40, z / 40) - 0.5);
    const double r = std::hypot(wx - volcano.x, wz - volcano.z);
    // The land around it is low, so that it stands alone.
    const double land = lerp(h, std::min(h, kVolcanoBase + 10), smoothstep(kVolcanoReach, Volcano::kFoot * 0.7, r));
    const double t = std::min(1.0, r / Volcano::kFoot);
    const double angle = std::atan2(wz - volcano.z, wx - volcano.x);
    // Gullies run straight down its sides.
    const double gully = std::abs(2 * noise2(seed ^ 3, std::cos(angle) * 5 + 9, std::sin(angle) * 5 + 9) - 1);
    const double rough = 5 * (fbm2(seed ^ 4, x / 17, z / 17, 3) - 0.5);
    double cone = kVolcanoBase + kVolcanoHeight * std::pow(1 - t, 1.5) - 11 * (1 - gully) * 4 * t * (1 - t) + rough * (1 - t);
    if (r < Volcano::kRim) {
        // One side of the rim is lower, where lava once ran out.
        const double notch = 9 * smoothstep(0.75, 1, std::cos(angle - 1.1));
        const double rim = cone - notch;
        cone = r < Volcano::kPool ? kCraterFloor - 0.6 - 2.5 * smoothstep(Volcano::kPool, Volcano::kPool - 5, r)
                                  : lerp(kCraterFloor + 0.4, rim, std::pow((r - Volcano::kPool) / (Volcano::kRim - Volcano::kPool), 1.35));
    }
    return r < Volcano::kFoot * 0.5 ? cone : std::max(land, cone);
}

}  // namespace

std::optional<Volcano> volcano_near(std::uint64_t seed, double x, double z) {
    const auto cell = [](double v) { return static_cast<int>(std::floor(v / (kVolcanoEvery * kRegion))); };
    const int cx = cell(x), cz = cell(z);
    // Between four cities, where no freeway passes: both of the region's numbers are odd.
    const std::uint64_t pick = hash_at(seed ^ 0xb01c, cx, 0, cz);
    int region_x = cx * kVolcanoEvery + 1 + 2 * static_cast<int>(pick % 3);
    const int region_z = cz * kVolcanoEvery + 1 + 2 * static_cast<int>(pick / 3 % 3);
    if (std::abs(region_x) < 2 && std::abs(region_z) < 2) {
        region_x += region_x > 0 ? 2 : -2;  // the capital has its own mountain; this stays within the cell
    }
    const Volcano volcano{(region_x + 0.5) * kRegion, (region_z + 0.5) * kRegion, kCraterFloor};
    return std::hypot(x - volcano.x, z - volcano.z) < kVolcanoReach ? std::optional(volcano) : std::nullopt;
}

double shape_peaks(std::uint64_t seed, double x, double z, double h, double highland) {
    const double up = highland * smoothstep(kSea + 18, kSea + 55, h);
    if (up > 0) {
        // Sharp crests, and gullies that water cut into the slopes.
        const double crest = 1 - std::abs(2 * fbm2(seed ^ 0x21, x / 150, z / 150, 4) - 1);
        h += up * 34 * (crest * crest * crest - 0.3);
        const double channel = 1 - std::abs(2 * fbm2(seed ^ 0x22, x / 62, z / 62, 3) - 1);
        h -= up * 15 * std::pow(channel, 4);
        // In places the slope breaks into cliffs with sloping ledges between them, at heights that wander.
        const double cliffs = up * smoothstep(0.47, 0.6, fbm2(seed ^ 0x23, x / 210, z / 210, 2));
        if (cliffs > 0) {
            constexpr double kStep = 21;
            const double at = (h + 30 * (fbm2(seed ^ 0x24, x / 95, z / 95, 3) - 0.5)) / kStep;
            const double part = at - std::floor(at);
            const double ledge = part * 0.3 + 0.7 * smoothstep(0.55, 0.7, part);
            h += cliffs * (ledge - part) * kStep;
        }
    }
    h = std::min(h, kHighest);
    if (const auto volcano = volcano_near(seed, x, z)) {
        h = volcano_height(seed, *volcano, x, z, h);
    }
    return h;
}

}  // namespace nature
