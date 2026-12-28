#include "country/boats.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace {

// Half the width of a hull at t, from -1 at the bow to 1 at the stern.
double beam_at(double t, double beam) { return beam * (t < 0 ? std::sqrt(std::max(0.0, 1 - std::pow(-t, 2.1))) : 1 - 0.2 * t * t); }

}  // namespace

void rowing_boat(const Frame& f, int u, int v, int y, std::string_view wood, std::string_view paint) {
    const std::string planks(paint), slab = std::string(wood) + "_slab[type=bottom]";
    for (int k = -2; k <= 2; ++k) {
        for (int a = -1; a <= 1; ++a) {
            if (k == -2 && a != 0) {
                continue;  // the pointed bow
            }
            const bool side = a != 0 || k == -2 || k == 2;
            f.put(u + a, y, v + k, side ? planks : slab);
        }
    }
    f.put(u, y + 1, v - 2, slab);
}

void sailing_boat(const Frame& f, int u, int v, std::string_view paint, std::string_view sail) {
    constexpr int kHalf = 6, kMast = 14;
    const std::string hull(paint), cloth(sail);
    for (int k = -kHalf; k <= kHalf; ++k) {
        const double t = static_cast<double>(k) / kHalf;
        for (int a = -2; a <= 2; ++a) {
            const double half = beam_at(t, 2.4);
            if (std::abs(a) > half && a != 0) {
                continue;
            }
            const bool shell = std::abs(a) > half - 1 || std::abs(k) == kHalf;
            if (std::abs(a) <= half - 0.9 || a == 0) {
                f.put(u + a, sea_level - 1, v + k, hull);
            }
            f.put(u + a, sea_level, v + k, hull);
            f.put(u + a, sea_level + 1, v + k, shell ? "smooth_quartz_slab[type=bottom]" : k > 1 && k < 5 ? "air" : "birch_slab[type=bottom]");
        }
    }
    f.put(u, sea_level + 1, v - kHalf - 1, "birch_fence");
    f.put(u, sea_level + 1, v + 4, f.facing("birch_stairs", Side::back, "half=bottom"));
    for (int k = 1; k <= kMast; ++k) {
        f.put(u, sea_level + k, v - 1, "stripped_birch_log[axis=y]");
    }
    // The mainsail behind the mast, the foresail before it.
    for (int k = 0; k <= 5; ++k) {
        f.put(u, sea_level + 3, v + k, f.axis("stripped_birch_log", Side::back));
    }
    for (int h = 4; h <= kMast - 1; ++h) {
        const int out = static_cast<int>(std::lround((kMast - h) * 0.52));
        for (int k = 0; k < out; ++k) {
            f.put(u, sea_level + h, v + k, cloth);
        }
        if (h < 11 && h > 2) {
            for (int k = 2; k <= 1 + (11 - h) / 2; ++k) {
                f.put(u, sea_level + h, v - k, "white_wool");
            }
        }
    }
}

void motor_yacht(const Frame& f, int u, int v, std::string_view paint) {
    constexpr int kHalf = 7;
    const std::string stripe(paint);
    for (int k = -kHalf; k <= kHalf; ++k) {
        const double t = static_cast<double>(k) / kHalf;
        for (int a = -2; a <= 2; ++a) {
            const double half = beam_at(t, 2.5);
            if (std::abs(a) > half && a != 0) {
                continue;
            }
            const bool shell = std::abs(a) > half - 1 || std::abs(k) == kHalf;
            if (!shell || std::abs(k) < 5) {
                f.put(u + a, sea_level - 1, v + k, "white_concrete");
            }
            f.put(u + a, sea_level, v + k, shell ? stripe : "white_concrete");
            f.put(u + a, sea_level + 1, v + k, shell ? "white_concrete" : "birch_planks");
            if (shell && k < -2) {
                f.put(u + a, sea_level + 2, v + k, "iron_bars");
            }
        }
    }
    // Cabin with dark windows, and a sun deck on its roof.
    for (int k = -2; k <= 3; ++k) {
        for (int a = -1; a <= 1; ++a) {
            const bool edge = std::abs(a) == 1 || k == -2 || k == 3;
            for (int h = 2; h <= 3; ++h) {
                f.put(u + a, sea_level + h, v + k, !edge || (k == 3 && a == 0) ? "air" : h == 3 ? "black_stained_glass" : "white_concrete");
            }
            f.put(u + a, sea_level + 4, v + k, k == -2 ? "smooth_quartz_slab[type=bottom]" : "white_concrete");
        }
    }
    f.put(u, sea_level + 5, v - 1, f.facing("smooth_quartz_stairs", Side::front, "half=bottom"));
    f.put(u, sea_level + 5, v + 1, "smooth_quartz_slab[type=bottom]");
    f.put(u, sea_level + 5, v + 3, "waxed_lightning_rod[facing=up]");
    f.put(u, sea_level + 2, v + 5, f.facing("smooth_quartz_stairs", Side::back, "half=bottom"));
}
