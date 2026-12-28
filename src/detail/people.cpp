#include "detail/people.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include "detail/town.hpp"

namespace {

constexpr std::string_view kPrefix = "minecraft:";  // of every state's name

// The streets of a modern city, as metro/metro.cpp lays them: one every 64 blocks, the middle one a boulevard.
constexpr int kStreets = 64, kFirst = 64, kLast = 448, kBoulevard = 256;

struct StreetHere {
    int off = 1000;  // from the middle of the nearest street, without a sign
    bool wide = false;
    bool on_road() const { return off <= (wide ? 12 : 3); }
    // Where people wait for the lights.
    bool at_corner() const { return off <= (wide ? 18 : 10); }
    bool on_lane() const { return wide ? off >= 13 && off <= 14 : off >= 5 && off <= 6; }
};
StreetHere street_at(int across) {
    const int line = (across + kStreets / 2) / kStreets * kStreets;
    return line < kFirst || line > kLast ? StreetHere{} : StreetHere{std::abs(across - line), line == kBoulevard};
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
            }
        }
        // Two passes over the region cost less than keeping the first one up to date with everything the stalls change.
        set_up_stalls(town, before);
    }
    // A survey knows only the states there are when it is made, and shops are going to open their doors.
    for (std::size_t i = 0, count = town.world.palette().states().size(); i < count; ++i) {
        std::string state = town.world.palette().states()[i];
        if (const auto at = state.find("open=false"); state.contains("_door[") && at != std::string::npos) {
            town.world.id(state.replace(at, 10, "open=true").substr(kPrefix.size()));
        }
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
            const bool within = x > kFirst - 40 && x < kLast + 40 && z > kFirst - 40 && z < kLast + 40;
            const StreetHere ns = street_at(x), ew = street_at(z);
            town.level(x, z) = static_cast<std::int16_t>(within ? feet : 0);
            town.road(x, z) = ns.on_road() || ew.on_road() ? 1 : 0;
            town.lane(x, z) = town.road(x, z) == 0 && (ns.on_lane() || ew.on_lane() || (ns.at_corner() && ew.at_corner())) ? 1 : 0;
            const double out = std::max(std::abs(x - region_size / 2), std::abs(z - region_size / 2));
            town.busy(x, z) = static_cast<float>(within ? lerp(1, 0.12, clamp01((out - 80) / 120)) : 0);
        }
    }
    for (int a = kFirst; a <= kLast; a += kStreets) {
        for (int b = kFirst; b <= kLast; b += kStreets) {
            for (const int side_x : {-1, 1}) {
                for (const int side_z : {-1, 1}) {
                    const int off_x = a == kBoulevard ? 14 : 6, off_z = b == kBoulevard ? 14 : 6;
                    add_start(town, world.x0() + a + side_x * off_x, world.z0() + b + side_z * off_z, feet);
                }
            }
        }
    }
    populate(town);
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
