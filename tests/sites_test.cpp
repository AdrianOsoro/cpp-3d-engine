// Big places in the countryside keep clear of roads, villages, borders and each other.
#include <array>
#include <map>
#include <print>

#include "check.hpp"
#include "country/sites.hpp"

int main() {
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
