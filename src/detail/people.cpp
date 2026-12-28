#include "detail/people.hpp"

#include <algorithm>
#include <cmath>

#include "country/resort.hpp"
#include "country/sites.hpp"
#include "detail/town.hpp"
#include "metro/layout.hpp"

namespace jobs {

namespace {

// A street of a modern city seen from a place on or near it.
struct StreetHere {
    int off = 1000;  // from its middle, without a sign
    int road = 0, kerb = 0;
    bool on_road() const { return off <= road; }
    // Where people wait for the lights.
    bool at_corner() const { return off <= kerb + 4; }
    bool on_lane() const { return off > road && off <= kerb; }
};
StreetHere street_at(int across) {
    StreetHere here;
    for (const metro::StreetLine& s : metro::street_lines()) {
        if (std::abs(across - s.line) < here.off) {
            here = {std::abs(across - s.line), s.road(), s.kerb()};
        }
    }
    return here;
}

void explore(Town& town, Survey& survey) {
    for (const Vec3& start : town.starts) {
        if (const int half = survey.feet_near(start.x, start.y, start.z, 6, false)) {
            survey.explore_from(start.x, half, start.z);
        }
    }
}

void populate(Town& town) {
    // `level` begins as a guess. Where nobody can walk under the open sky at about that height it becomes 0, but indoors
    // the guess stays, because shops lie at street level too.
    Map<std::int16_t> guess = town.level;
    {
        Survey before(town.world);
        explore(town, before);
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                constexpr int kAbout = 4;
                const int half = guess(x, z) == 0 ? 0 : before.feet_near(town.x(x), guess(x, z), town.z(z), kAbout);
                town.level(x, z) = static_cast<std::int16_t>(half != 0 && before.under_sky(town.x(x), half, town.z(z)) ? half : 0);
                // Car parks and forecourts are surfaced like roads, and vehicles use them.
                if (half != 0 && town.kind != PlaceKind::old_town && before.is(town.x(x), bottom_y + (half - 1) / 2, town.z(z), Survey::kRoadway)) {
                    town.road(x, z) = 1;
                }
            }
        }
        // Two passes over the region cost less than keeping the first one up to date with everything the stalls change.
        set_up_stalls(town, before);
    }
    Survey after(town.world);
    explore(town, after);
    fill_open_ground(town, after);
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (town.level(x, z) == 0) {
                town.level(x, z) = guess(x, z);
            }
        }
    }
    find_work(town, after);
    settle_posts(town, after);
}

void add_start(Town& town, double x, double z, int half) {
    const int cx = static_cast<int>(std::floor(x)), cz = static_cast<int>(std::floor(z));
    if (town.world.inside(cx, bottom_y, cz)) {
        town.starts.push_back({cx, half, cz});
    }
}

void bring_to_city(World& world, const Atlas& atlas, const CitySite& site) {
    Town town(world, PlaceKind::city, atlas.climate(site.x, site.z), atlas.seed());
    const int feet = Survey::half_of(site.ground + 1);
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const bool within = x > metro::kFirst - 40 && x < metro::kLast + 40 && z > metro::kFirst - 40 && z < metro::kLast + 40;
            const StreetHere ns = street_at(x), ew = street_at(z);
            town.level(x, z) = static_cast<std::int16_t>(within ? feet : 0);
            town.modern(x, z) = 1;
            town.road(x, z) = ns.on_road() || ew.on_road() ? 1 : 0;
            town.lane(x, z) = town.road(x, z) == 0 && (ns.on_lane() || ew.on_lane() || (ns.at_corner() && ew.at_corner())) ? 1 : 0;
            const double out = std::max(std::abs(x - region_size / 2), std::abs(z - region_size / 2));
            town.busy(x, z) = static_cast<float>(within ? lerp(1, 0.12, clamp01((out - 80) / 120)) : 0);
        }
    }
    // Bays in drives and yards are paved like a garden path, so only the layout tells that a car belongs there.
    for (const metro::ParkingBay& bay : metro::parking_bays(site, atlas.seed())) {
        const bool along_x = bay.heading == Dir::east || bay.heading == Dir::west;
        const double half_x = (along_x ? bay.length : bay.width) / 2.0, half_z = (along_x ? bay.width : bay.length) / 2.0;
        for (int z = static_cast<int>(std::floor(bay.z - half_z)); z < bay.z + half_z; ++z) {
            for (int x = static_cast<int>(std::floor(bay.x - half_x)); x < bay.x + half_x; ++x) {
                if (Map<int>::inside(x - world.x0(), z - world.z0())) {
                    town.road(x - world.x0(), z - world.z0()) = 1;
                }
            }
        }
    }
    for (const metro::StreetLine& ns : metro::street_lines()) {
        for (const metro::StreetLine& ew : metro::street_lines()) {
            for (const int side_x : {-1, 1}) {
                for (const int side_z : {-1, 1}) {
                    add_start(town, world.x0() + ns.line + side_x * (ns.kerb() - 1), world.z0() + ew.line + side_z * (ew.kerb() - 1), feet);
                }
            }
        }
    }
    populate(town);
}

// How many people a big place draws, or 0 where only those who work there belong.
float visitors_of(SiteKind kind) {
    switch (kind) {
        case SiteKind::theme_park: return 0.75F;
        case SiteKind::festival: return 0.9F;
        case SiteKind::zoo: return 0.55F;
        case SiteKind::race_track:
        case SiteKind::ski_resort:
        case SiteKind::camp_site: return 0.25F;
        case SiteKind::airport:
        case SiteKind::monastery:
        case SiteKind::castle_ruin: return 0.12F;
        default: return 0;
    }
}

void open_sites(Town& town, const Atlas& atlas, int region_x, int region_z) {
    for (const Site& site : sites_in(atlas, region_x, region_z)) {
        for (int z = site.z0; z <= site.z1; ++z) {
            for (int x = site.x0; x <= site.x1; ++x) {
                const int cx = x - town.world.x0(), cz = z - town.world.z0();
                if (Map<int>::inside(cx, cz)) {
                    town.level(cx, cz) = static_cast<std::int16_t>(Survey::half_of(site.ground + 1));
                    // Their edges are fences and hedges.
                    constexpr int kEdge = 5;
                    const bool within = std::min({x - site.x0, site.x1 - x, z - site.z0, site.z1 - z}) >= kEdge;
                    town.busy(cx, cz) = within ? visitors_of(site.kind) : 0;
                    town.modern(cx, cz) = 1;
                }
            }
        }
        add_start(town, site.road_x, site.road_z, Survey::half_of(site.road_height + 1));
        // The gate may be shut, or the way in too steep for this map; begin inside as well.
        for (const auto& [part_x, part_z] : {std::pair{0.5, 0.5}, {0.25, 0.5}, {0.75, 0.5}, {0.5, 0.25}, {0.5, 0.75}}) {
            add_start(town, lerp(site.x0, site.x1, part_x), lerp(site.z0, site.z1, part_z), Survey::half_of(site.ground + 1));
        }
    }
}

void open_beaches(Town& town, const Atlas& atlas, int region_x, int region_z) {
    for (const Resort& resort : find_coast(atlas, region_x, region_z).resorts) {
        const bool warm = resort.kind != ResortKind::winter_harbour;
        for (const Zone& zone : resort.zones) {
            const float busy = zone.kind == ZoneKind::promenade  ? 0.8F
                               : zone.kind == ZoneKind::funfair  ? 0.8F
                               : zone.kind == ZoneKind::sand     ? (warm ? 0.6F : 0.05F)
                               : zone.kind == ZoneKind::marina   ? 0.3F
                               : zone.kind == ZoneKind::pier     ? 0.5F
                               : zone.kind == ZoneKind::car_park || zone.kind == ZoneKind::swimming ? 0.0F
                                                                                                    : 0.3F;
            const bool along_x = zone.x1 - zone.x0 > zone.z1 - zone.z0;
            for (int z = zone.z0; z <= zone.z1; ++z) {
                for (int x = zone.x0; x <= zone.x1; ++x) {
                    const int cx = x - town.world.x0(), cz = z - town.world.z0();
                    if (!Map<int>::inside(cx, cz) || zone.kind == ZoneKind::swimming) {
                        continue;
                    }
                    town.modern(cx, cz) = 1;
                    town.busy(cx, cz) = std::max(town.busy(cx, cz), busy);
                    town.road(cx, cz) = zone.kind == ZoneKind::car_park ? 1 : 0;
                    if (zone.kind == ZoneKind::sand) {
                        town.beach(cx, cz) = warm ? 1 : 0;
                        continue;  // it slopes to the water, as the atlas says
                    }
                    town.level(cx, cz) = static_cast<std::int16_t>(Survey::half_of(zone.y + 1));
                    // The middle of a promenade stays free, and a pier is too narrow for stalls.
                    const int across = along_x ? z - (zone.z0 + zone.z1) / 2 : x - (zone.x0 + zone.x1) / 2;
                    town.lane(cx, cz) = zone.kind == ZoneKind::pier || (zone.kind == ZoneKind::promenade && std::abs(across) <= 1) ? 1 : 0;
                }
            }
            add_start(town, (zone.x0 + zone.x1) / 2.0, (zone.z0 + zone.z1) / 2.0, Survey::half_of(zone.y + 1));
        }
    }
}

void bring_to_country(World& world, const Atlas& atlas, int region_x, int region_z) {
    const auto village = atlas.village(region_x, region_z);
    Town town(world, PlaceKind::country, atlas.climate(world.x0() + region_size / 2.0, world.z0() + region_size / 2.0), atlas.seed());
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const double land = atlas.ground(town.x(x) + 0.5, town.z(z) + 0.5);
            town.level(x, z) = static_cast<std::int16_t>(land < sea_level ? 0 : Survey::half_of(std::floor(land) + 1));
            if (village) {
                constexpr double kMiddle = 25, kEdge = 95;
                const double away = std::hypot(town.x(x) - village->x, town.z(z) - village->z);
                town.busy(x, z) = static_cast<float>(away > kEdge ? 0 : lerp(0.75, 0.15, clamp01((away - kMiddle) / (kEdge - kMiddle))));
            }
        }
    }
    for (const auto& road : atlas.roads(region_x, region_z)) {
        const bool on_foot = road->kind == RoadKind::path || road->kind == RoadKind::dirt;
        const double half = road->kind == RoadKind::path ? 1.2 : half_width_of(road->kind);
        for (std::size_t i = 0; i < road->points.size(); ++i) {
            const RoadPoint& p = road->points[i];
            const int px = static_cast<int>(std::floor(p.x)) - world.x0(), pz = static_cast<int>(std::floor(p.z)) - world.z0(), reach = static_cast<int>(half + 1);
            for (int b = -reach; b <= reach; ++b) {
                for (int a = -reach; a <= reach; ++a) {
                    if (Map<int>::inside(px + a, pz + b) && std::hypot(a, b) <= half) {
                        (on_foot ? town.lane : town.road)(px + a, pz + b) = 1;
                        town.level(px + a, pz + b) = static_cast<std::int16_t>(Survey::half_of(p.height + 1));
                    }
                }
            }
            constexpr std::size_t kEvery = 6;
            if (i % kEvery == 0 && road->kind != RoadKind::freeway && p.carried == Carried::ground) {
                add_start(town, p.x, p.z, Survey::half_of(p.height + 1));
            }
        }
    }
    open_sites(town, atlas, region_x, region_z);
    open_beaches(town, atlas, region_x, region_z);
    // Houses stand on ground levelled with the road before them, which may differ from the land. Paths cross roads.
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (town.lane(x, z) != 0) {
                town.road(x, z) = 0;
            }
        }
    }
    populate(town);
}

}  // namespace

void bring_people(World& world, const Atlas& atlas) {
    const int region_x = world.x0() / region_size, region_z = world.z0() / region_size;
    if (const auto site = atlas.city(region_x, region_z)) {
        bring_to_city(world, atlas, *site);
    } else {
        bring_to_country(world, atlas, region_x, region_z);
    }
}

void bring_people_to_capital(World& world, const CityPlan& plan, std::uint64_t seed) {
    Town town(world, PlaceKind::old_town, Climate::mild, seed);
    constexpr double kMarket = 34;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const Use use = plan.use(x, z);
            const bool walkable = use != Use::sea && use != Use::river;
            town.level(x, z) = static_cast<std::int16_t>(walkable ? Survey::half_of(plan.height(x, z) + 1) : 0);
            const double from_market = std::hypot(x - plan.market.x, z - plan.market.z);
            const double here = use == Use::plaza ? 0.9 : use == Use::quay ? 0.55 : use == Use::main_road ? 0.45 : use == Use::street ? 0.35 : use == Use::open || use == Use::apron ? 0.22 : 0;
            town.busy(x, z) = static_cast<float>(from_market < kMarket && is_road(use) ? 1 : here);
        }
    }
    for (const Road& road : plan.roads) {
        // One walks in the middle of a street, and beside the carts on a wide road.
        const double half = std::max(1.3, road.width / 2.0 - 1.8);
        const int reach = static_cast<int>(half + 1);
        for (std::size_t i = 0; i < road.samples.size(); i += 2) {
            const RoadSample& s = road.samples[i];
            const int px = static_cast<int>(std::floor(s.x)), pz = static_cast<int>(std::floor(s.z));
            if (std::hypot(s.x - plan.market.x, s.z - plan.market.z) > kMarket - 10) {
                for (int b = -reach; b <= reach; ++b) {
                    for (int a = -reach; a <= reach; ++a) {
                        if (Map<int>::inside(px + a, pz + b) && std::hypot(a, b) <= half) {
                            town.lane(px + a, pz + b) = 1;
                        }
                    }
                }
            } else if (Map<int>::inside(px, pz)) {
                town.lane(px, pz) = 1;
            }
            if (i % 20 == 0) {
                add_start(town, s.x, s.z, Survey::half_of(s.height + 1));
            }
        }
    }
    populate(town);
}

}  // namespace jobs
