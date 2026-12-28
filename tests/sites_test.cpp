// Big places in the countryside keep clear of roads, villages, borders and each other.
#include <array>
#include <map>
#include <print>

#include "check.hpp"
#include "country/resort.hpp"
#include "country/sites.hpp"

// A beach resort may take the room of a farm track, but not of anything that is built beside the roads, nor cut the only
// way to a sight.
void resorts_leave_room() {
    int resorts = 0, on_top = 0, cut_off = 0;
    for (const std::uint64_t seed : {1, 2, 3}) {
        const Atlas atlas(seed);
        for (int z = -4; z <= 4; ++z) {
            for (int x = -4; x <= 4; ++x) {
                const Coast coast = find_coast(atlas, x, z);
                for (const Resort& r : coast.resorts) {
                    ++resorts;
                    const int ax = r.wx(0, r.sea_end), az = r.wz(0, r.sea_end), bx = r.wx(r.length - 1, r.back), bz = r.wz(r.length - 1, r.back);
                    for (const Footprint& g : atlas.built_up(x, z)) {
                        on_top += std::min(ax, bx) <= g.x1 && std::max(ax, bx) >= g.x0 && std::min(az, bz) <= g.z1 && std::max(az, bz) >= g.z0 ? 1 : 0;
                    }
                    for (const auto& road : atlas.roads(x, z)) {
                        const RoadPoint& end = road->points.back();
                        const bool to_a_sight = std::ranges::any_of(atlas.sights(x, z), [&](const Sight& s) { return std::hypot(s.x - end.x, s.z - end.z) < 3; });
                        cut_off += to_a_sight && in_the_way(r, *road) ? 1 : 0;
                    }
                }
            }
        }
    }
    std::println("{} resorts, {} on top of something, {} across the track to a sight", resorts, on_top, cut_off);
    CHECK(resorts > 10);
    CHECK(on_top == 0);
    CHECK(cut_off == 0);
}

int main() {
    resorts_leave_room();
    std::vector<SiteKind> all;
    for (int kind = 0; kind <= static_cast<int>(SiteKind::camp_site); ++kind) {
        all.push_back(static_cast<SiteKind>(kind));
    }
    const Atlas atlas(1), again(1);
    std::map<SiteKind, int> seen;
    int regions = 0, built = 0;
    for (int rz = -3; rz <= 3; ++rz) {
        for (int rx = -3; rx <= 3; ++rx) {
            const auto sites = sites_in(atlas, rx, rz, all);
            if ((rx == 0 && rz == 0) || atlas.city(rx, rz)) {
                CHECK(sites.empty());
                continue;
            }
            ++regions;
            const auto repeat = sites_in(again, rx, rz, all);
            CHECK(repeat.size() == sites.size());
            for (std::size_t i = 0; i < sites.size() && i < repeat.size(); ++i) {
                const Site& a = sites[i];
                ++seen[a.kind];
                CHECK(a.kind == repeat[i].kind && a.x0 == repeat[i].x0 && a.z0 == repeat[i].z0 && a.ground == repeat[i].ground && a.seed == repeat[i].seed);
                CHECK(a.x0 >= rx * region_size && a.x1 < (rx + 1) * region_size && a.z0 >= rz * region_size && a.z1 < (rz + 1) * region_size);
                for (std::size_t k = 0; k < i; ++k) {
                    const Site& b = sites[k];
                    CHECK(a.kind != b.kind);
                    CHECK(a.x1 < b.x0 || b.x1 < a.x0 || a.z1 < b.z0 || b.z1 < a.z0);
                }
                for (const Footprint& g : atlas.built_up(rx, rz)) {
                    ++built;
                    CHECK(a.x1 < g.x0 || g.x1 < a.x0 || a.z1 < g.z0 || g.z1 < a.z0);
                }
                for (const auto& road : atlas.roads(rx, rz)) {
                    for (const RoadPoint& p : road->points) {
                        const double edge = half_width_of(road->kind);
                        CHECK(p.x < a.x0 - edge || p.x > a.x1 + edge || p.z < a.z0 - edge || p.z > a.z1 + edge);
                    }
                }
            }
        }
    }
    std::println("{} countryside regions", regions);
    for (const auto& [kind, count] : seen) {
        std::println("kind {}: {}", static_cast<int>(kind), count);
    }
    CHECK(built > 0);
    CHECK(sites_in(atlas, 1, 0).size() <= offered_sites().size());
}
