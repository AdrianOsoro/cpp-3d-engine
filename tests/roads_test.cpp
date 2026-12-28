// The road network must be the same whoever asks, gentle enough to drive, and joined where it claims to be.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <print>
#include <utility>
#include <vector>

#include "check.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"
#include "country/region.hpp"

namespace {

constexpr int kReach = 5;  // regions looked at in each direction
constexpr std::array<std::uint64_t, 3> kSeeds{1, 2, 3};

using RoadPtr = std::shared_ptr<const Highway>;

bool same(const Highway& a, const Highway& b) {
    return a.kind == b.kind && std::ranges::equal(a.points, b.points, [](const RoadPoint& p, const RoadPoint& q) {
               return p.x == q.x && p.z == q.z && p.height == q.height && p.along_x == q.along_x && p.along_z == q.along_z && p.carried == q.carried && p.slope == q.slope;
           });
}

bool touches(const Highway& road, int region_x, int region_z) {
    const double x = region_x * region_size, z = region_z * region_size;
    return std::ranges::any_of(road.points, [&](const RoadPoint& p) { return p.x >= x && p.x < x + region_size && p.z >= z && p.z < z + region_size; });
}

// Two maps that are asked in different orders agree about every road, and a road that runs into a neighbouring region
// is on that region's list too.
void neighbours_agree(std::uint64_t seed) {
    constexpr int kSpan = 3;
    const Atlas forward(seed), backward(seed);
    std::map<std::pair<int, int>, std::vector<RoadPtr>> first, second;
    for (int z = -kSpan; z <= kSpan; ++z) {
        for (int x = -kSpan; x <= kSpan; ++x) {
            first[{x, z}] = forward.roads(x, z);
            second[{-z, -x}] = backward.roads(-z, -x);
        }
    }
    int crossing = 0;
    for (const auto& [region, roads] : first) {
        const std::vector<RoadPtr>& others = second.at(region);
        CHECK(roads.size() == others.size());
        for (std::size_t i = 0; i < roads.size(); ++i) {
            CHECK(same(*roads[i], *others[i]));
        }
        for (const auto& [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const auto beside = second.find({region.first + dx, region.second + dz});
            if (beside == second.end()) {
                continue;
            }
            for (const RoadPtr& road : roads) {
                if (touches(*road, beside->first.first, beside->first.second)) {
                    ++crossing;
                    CHECK(std::ranges::count_if(beside->second, [&](const RoadPtr& other) { return same(*road, *other); }) == 1);
                }
            }
        }
    }
    std::println("seed {}: {} roads agree across borders", seed, crossing);
    CHECK(crossing > 0);
}

constexpr double steepest_allowed(RoadKind kind) {
    switch (kind) {
        case RoadKind::freeway: return 0.09;
        case RoadKind::paved: return 0.255;
        case RoadKind::dirt: return 0.45;
        case RoadKind::path: return 0.65;
        case RoadKind::ramp: return 0.165;
        case RoadKind::rail: return 0.055;
    }
    return 0;
}

// The smallest radius a road may bend with, for the vehicles and the speed it is made for.
constexpr double tightest_allowed(RoadKind kind) {
    switch (kind) {
        case RoadKind::freeway: return 100;
        case RoadKind::paved: return 30;
        case RoadKind::dirt: return 12;
        case RoadKind::path: return 5;
        case RoadKind::ramp: return 25;
        case RoadKind::rail: return 150;
    }
    return 0;
}

// Measured over four blocks before and after each point.
void bends_gently(const Highway& road) {
    constexpr std::size_t kSpan = 4;
    for (std::size_t i = kSpan; i + kSpan < road.points.size(); ++i) {
        const RoadPoint &a = road.points[i - kSpan], &b = road.points[i], &c = road.points[i + kSpan];
        const double px = b.x - a.x, pz = b.z - a.z, qx = c.x - b.x, qz = c.z - b.z;
        const double turned = std::abs(std::atan2(px * qz - pz * qx, px * qx + pz * qz));
        CHECK((std::hypot(px, pz) + std::hypot(qx, qz)) / 2 >= tightest_allowed(road.kind) * turned);
    }
}

void is_smooth(const Highway& road) {
    CHECK(road.points.size() > 1);
    for (std::size_t i = 1; i < road.points.size(); ++i) {
        const RoadPoint &p = road.points[i - 1], &q = road.points[i];
        const double step = std::hypot(q.x - p.x, q.z - p.z);
        CHECK(step > 0 && step < 2);
        CHECK(std::abs(q.height - p.height) <= steepest_allowed(road.kind) * step);
        CHECK(std::abs(std::hypot(q.along_x, q.along_z) - 1) < 1e-6);
    }
}

bool within(const RoadPoint& p, const Footprint& g) { return p.x >= g.x0 && p.x <= g.x1 && p.z >= g.z0 && p.z <= g.z1; }

// Traffic moves between the end of a ramp and the road there: they must be level and close, and head the same way on a
// freeway. A paved road is met at a corner, where only place and height count.
void joins(const RoadPoint& end, const RoadSpot& spot, bool on_freeway) {
    const RoadPoint& road = spot.road->points[spot.point];
    const double dx = end.x - road.x, dz = end.z - road.z;
    const double across = std::abs(dz * road.along_x - dx * road.along_z), along = std::abs(dx * road.along_x + dz * road.along_z);
    CHECK(std::abs(end.height - road.height) < 0.6);
    CHECK(along < 2);
    if (on_freeway) {
        CHECK(std::abs(across - kOuterLane) < 1);
        CHECK(std::abs(end.along_x * road.along_x + end.along_z * road.along_z) > 0.98);
        // On the kerb's side for the way it is driven.
        const double way = end.along_x * road.along_x + end.along_z * road.along_z;
        CHECK((dz * road.along_x - dx * road.along_z) * way * kKerbSide > 0);
    } else {
        CHECK(across < 2);
    }
}

void ramp_joins(const Highway& ramp) {
    CHECK(ramp.kind == RoadKind::ramp);
    CHECK(ramp.from.road && ramp.to.road);
    CHECK(ramp.from.road->kind == RoadKind::freeway || ramp.to.road->kind == RoadKind::freeway);
    joins(ramp.points.front(), ramp.from, ramp.from.road->kind == RoadKind::freeway);
    joins(ramp.points.back(), ramp.to, ramp.to.road->kind == RoadKind::freeway);
}

void network_holds(std::uint64_t seed) {
    const Atlas atlas(seed);
    std::map<RoadKind, int> seen;
    int interchanges = 0, rest_areas = 0;
    for (int z = -kReach; z <= kReach; ++z) {
        for (int x = -kReach; x <= kReach; ++x) {
            const std::vector<RoadPtr> roads = atlas.roads(x, z);
            for (const RoadPtr& road : roads) {
                is_smooth(*road);
                bends_gently(*road);
                ++seen[road->kind];
                if (road->kind == RoadKind::ramp) {
                    ramp_joins(*road);
                } else if (road->kind == RoadKind::freeway) {
                    CHECK(road->points[0].height == road->points[3].height);
                    CHECK(road->points.back().height == road->points[road->points.size() - 4].height);
                }
            }
            const auto listed = [&](const RoadPtr& road) { return std::ranges::find(roads, road) != roads.end(); };
            if (const auto junction = atlas.junction(x, z)) {
                const RoadPoint &above = junction->paved.road->points[junction->paved.point], &freeway = junction->freeway.road->points[junction->freeway.point];
                CHECK(std::hypot(above.x - freeway.x, above.z - freeway.z) < 2);
                CHECK((above.height > freeway.height) == junction->over);
                CHECK(std::abs(above.height - freeway.height) > 5);  // a lorry fits beneath
                if (junction->has_ramps()) {
                    ++interchanges;
                    CHECK(std::ranges::all_of(junction->ramps, listed));
                }
            }
            if (const auto area = atlas.service_area(x, z)) {
                ++rest_areas;
                CHECK(area->lanes[0] || area->lanes[1]);
                for (const RoadPtr& lane : area->lanes) {
                    CHECK(!lane || listed(lane));
                    CHECK(!lane || std::ranges::any_of(atlas.built_up(x, z), [&](const Footprint& g) { return within(lane->points[lane->points.size() / 2], g); }));
                }
            }
        }
    }
    std::println("seed {}: {} interchanges, {} service areas", seed, interchanges, rest_areas);
    CHECK(interchanges > 0 && rest_areas > 0);
    for (const RoadKind kind : {RoadKind::freeway, RoadKind::paved, RoadKind::dirt, RoadKind::path, RoadKind::ramp, RoadKind::rail}) {
        CHECK(seen[kind] > 0);
    }
}

// Every street that a city is told to lead out goes on in exactly one road, at the street's own place and height.
void exits_go_on(std::uint64_t seed) {
    const Atlas atlas(seed);
    int found = 0;
    for (int z = -kReach; z <= kReach; ++z) {
        for (int x = -kReach; x <= kReach; ++x) {
            const auto site = atlas.city(x, z);
            const std::vector<CityExit> exits = atlas.exits(x, z);
            CHECK(site || exits.empty());
            for (const CityExit& exit : exits) {
                ++found;
                CHECK(exit.height == site->ground);
                CHECK(std::ranges::count_if(exits, [&](const CityExit& other) { return other.side == exit.side && other.line == exit.line; }) == 1);
                const bool freeway = exit.line == CityLines{}.freeway;
                CHECK((exit.onto == RoadKind::freeway) == freeway);
            }
        }
    }
    std::println("seed {}: {} streets lead out of cities", seed, found);
    CHECK(found > 0);
}

// In the finished world a car can turn from the paved road into every ramp and out of it again.
void ramps_are_open(const Atlas& atlas, int region_x, int region_z) {
    const auto junction = atlas.junction(region_x, region_z);
    CHECK(junction && junction->has_ramps());
    const auto world = std::make_unique<World>(region_x, region_z);
    generate_region(*world, atlas, atlas.seed());
    const auto& states = world->palette().states();
    for (const RoadPtr& ramp : junction->ramps) {
        const bool leaving = ramp->from.road->kind == RoadKind::freeway;
        constexpr std::size_t kLooked = 40;
        for (std::size_t i = 0; i < kLooked; ++i) {
            const RoadPoint& p = ramp->points[leaving ? ramp->points.size() - 1 - i : i];
            for (int k = 1; k <= 3; ++k) {
                const BlockId id = world->get(static_cast<int>(std::floor(p.x)), static_cast<int>(p.height) + k, static_cast<int>(std::floor(p.z)));
                const bool clear = id == air || (k == 1 && states[id].contains("slab"));
                if (!clear) {
                    std::println("{} on a ramp at {:.0f} {:.0f} {:.0f}", states[id], p.x, p.height + k, p.z);
                }
                CHECK(clear);
            }
        }
    }
}

}  // namespace

int main() {
    for (const std::uint64_t seed : kSeeds) {
        neighbours_agree(seed);
        network_holds(seed);
        exits_go_on(seed);
    }
    const Atlas atlas(1);
    ramps_are_open(atlas, -4, -1);  // the paved road is a bridge where the ramps meet it
    ramps_are_open(atlas, 5, 0);    // and here it passes below
}
