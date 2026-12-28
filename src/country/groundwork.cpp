#include "country/groundwork.hpp"

#include <algorithm>
#include <cmath>

bool Groundwork::on_road(int x, int z, float margin) const {
    if (!inside(x, z)) {
        return false;
    }
    const int lx = x - world.x0(), lz = z - world.z0();
    for (const Map<RoadCell>* layer : {&roads.freeway, &roads.rail, &roads.minor}) {
        const RoadCell& cell = (*layer)(lx, lz);
        if (cell.point != nullptr && cell.out <= margin) {
            return true;
        }
    }
    return false;
}

bool Groundwork::is_free(const Plot& plot, int u0, int v0, int u1, int v1, int slope, float from_roads) const {
    constexpr int kFromBorder = 5;
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            const int x = plot.x(u, v), z = plot.z(u, v);
            const int lx = x - world.x0(), lz = z - world.z0();
            if (lx < kFromBorder || lz < kFromBorder || lx >= region_size - kFromBorder || lz >= region_size - kFromBorder || is_used(x, z) ||
                on_road(x, z, from_roads) || std::abs(ground(x, z) - plot.y()) > slope || ground(x, z) <= sea_level) {
                return false;
            }
        }
    }
    return true;
}

void Groundwork::level(const Plot& plot, int u0, int v0, int u1, int v1, double bank_slope) {
    constexpr int kReach = 46;
    for (int v = v0 - kReach; v <= v1 + kReach; ++v) {
        for (int u = u0 - kReach; u <= u1 + kReach; ++u) {
            const int x = plot.x(u, v), z = plot.z(u, v);
            if (!inside(x, z) || on_road(x, z, 1)) {
                continue;
            }
            float& h = height(x - world.x0(), z - world.z0());
            const int out_u = std::max({u0 - u, u - u1, 0}), out_v = std::max({v0 - v, v - v1, 0});
            if (out_u == 0 && out_v == 0) {
                h = static_cast<float>(plot.y());
                used(x - world.x0(), z - world.z0()) = 1;
            } else if (!is_used(x, z)) {
                const double away = std::max(0.0, std::hypot(out_u, out_v) - 1) * bank_slope;
                h = static_cast<float>(std::clamp(static_cast<double>(h), plot.y() - away, plot.y() + away));
            }
        }
    }
}

void Groundwork::pave(const Plot& plot, int u0, int v0, int u1, int v1, const Mix& mix) const {
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            const int x = plot.x(u, v), z = plot.z(u, v);
            if (inside(x, z) && !on_road(x, z)) {
                world.set(x, plot.y(), z, mix.at(x, plot.y(), z));
            }
        }
    }
}
