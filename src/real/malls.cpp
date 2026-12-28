// Shopping centres: one hall as high as the outline, divided by rooms.cpp into avenues and shops; here glass roofs over the
// avenues and the names of the shops.
#include <algorithm>
#include <cmath>
#include <set>

#include "real/site.hpp"

namespace real::built {

bool is_mall(const Building& b, int area) {
    constexpr int kLeast = 5000;
    constexpr float kHigh = 14;
    const auto named = [&](std::string_view word) { return b.name.contains(word); };
    return area >= kLeast && b.height - b.from < kHigh && b.from < 3 && (b.sort == "mall" || (named("Shopping") && (named("Cent") || named("Town"))) || named("Westfield") || named("Northland") || named("Highpoint"));
}

void crown_mall(Job& j) {
    if (j.look.use_ground != Use::mall || j.lowest > 0) {
        return;
    }
    const Shape& s = j.shape;
    World& w = j.world;
    const BlockId glass = j.id("light_blue_stained_glass"), rib = j.id("white_concrete");
    std::set<int> named;
    constexpr int kEdge = 6;  // the roof is solid near the outer walls
    for (int z = std::max(s.z0, w.z0()); z < std::min(s.z0 + s.d, w.z0() + region_size); ++z) {
        for (int x = std::max(s.x0, w.x0()); x < std::min(s.x0 + s.w, w.x0() + region_size); ++x) {
            if (!s.inner(x, z) || j.field.owner(x, z) != j.index) {
                continue;
            }
            const double u = j.axis.u(x, z), v = j.axis.v(x, z);
            const MallPlace here = mall_place(u, v);
            if (here.key == kAvenue) {
                // Only the middle of an avenue is glazed: two steps away there is still avenue on every side.
                bool middle = s.deep(x, z) > kEdge;
                for (const Dir d : all_dirs) {
                    middle = middle && mall_place(j.axis.u(x + 2 * dx(d), z + 2 * dz(d)), j.axis.v(x + 2 * dx(d), z + 2 * dz(d))).key == kAvenue;
                }
                const int y = j.base + j.deck();
                if (middle && w.get(x, y, z) != j.id("sea_lantern")) {
                    w.set(x, y, z, std::abs(std::remainder(u + v, 8.0)) < 0.8 ? rib : glass);
                    w.set(x, y + 1, z, air);
                }
                continue;
            }
            // The name beside the way in, on the avenue's side.
            const auto shop = j.mall.find(here.key);
            if (shop == j.mall.end() || shop->second.name.empty() || here.deep > 1.6 || std::abs(here.off) < 3.4 || std::abs(here.off) > 4.6 || named.contains(here.key)) {
                continue;
            }
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d), nz = z + dz(d), y = j.base + 4;
                if (j.mine(nx, nz) && s.inner(nx, nz) && mall_place(j.axis.u(nx, nz), j.axis.v(nx, nz)).key == kAvenue && w.get(x, y, z) != air && w.get(nx, y, nz) == air) {
                    w.set(nx, y, nz, j.id("oak_wall_sign[facing=" + std::string(name_of(d)) + ",waterlogged=false]"));
                    w.write_on(nx, y, nz, sign_of(shop->second.name));
                    named.insert(here.key);
                    break;
                }
            }
        }
    }
}

}  // namespace real::built
