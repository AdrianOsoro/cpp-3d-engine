#include "country/dog_beach.hpp"

#include <algorithm>

std::optional<DogBeach> dog_beach_in(const Resort& r) {
    constexpr int kWide = 16, kFromEdge = 2, kSmallest = 80;  // blocks
    if (r.kind == ResortKind::winter_harbour || r.beach_to - r.beach_from < kSmallest) {
        return std::nullopt;
    }
    const auto free = [&](int u0, int u1) {
        const int ax = r.wx(u0, 0), bx = r.wx(u1, 0), az = r.wz(u0, 0), bz = r.wz(u1, 0);
        const bool along_x = az == bz;
        return std::ranges::none_of(r.zones, [&](const Zone& zone) {
            return zone.kind == ZoneKind::volleyball && (along_x ? zone.x0 <= std::max(ax, bx) && zone.x1 >= std::min(ax, bx) : zone.z0 <= std::max(az, bz) && zone.z1 >= std::min(az, bz));
        });
    };
    for (const bool first : {true, false}) {
        const int u0 = first ? r.beach_from + kFromEdge : r.beach_to - kFromEdge - kWide + 1, u1 = u0 + kWide - 1, fence = first ? u1 + 1 : u0 - 1;
        if (!free(std::min(u0, fence), std::max(u1, fence))) {
            continue;
        }
        int dry = 0;
        for (int u = u0; u <= u1; ++u) {
            dry = std::max(dry, r.shore[static_cast<std::size_t>(u)]);
        }
        const int v0 = dry + 3, v1 = r.promenade - 4;
        if (v1 - v0 >= 10) {
            return DogBeach{u0, v0, u1, v1, fence, v1 - 4};
        }
    }
    return std::nullopt;
}
