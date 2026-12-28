// The road network must be the same whoever asks, gentle enough to drive, and joined where it claims to be.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <iterator>
#include <memory>
#include <numeric>
#include <print>
#include <string_view>
#include <utility>
#include <vector>

#include "check.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"
#include "country/joints.hpp"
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

bool for_cars(RoadKind kind) { return kind == RoadKind::freeway || kind == RoadKind::paved || kind == RoadKind::dirt; }

// No road for cars just stops: each end lies on another road, on a city's street or at the capital's gate, at the same
// height. And all of them hang together, so one can drive from anywhere to anywhere. Ramps are the only one-way roads
// and lead from one road of this network to another, so they cannot trap anyone.
void roads_never_end(std::uint64_t seed) {
    constexpr int kFar = 8, kInner = kFar - 2, kCell = 8;
    constexpr double kTogether = 3;
    const Atlas atlas(seed);
    std::vector<RoadPtr> all;
    std::map<std::pair<int, int>, std::vector<std::pair<std::size_t, const RoadPoint*>>> near;
    std::map<std::pair<int, int>, std::size_t> cities;
    const auto cell = [](double v) { return static_cast<int>(std::floor(v / kCell)); };
    const auto region = [](double v) { return static_cast<int>(std::floor(v / region_size)); };
    for (int z = -kFar; z <= kFar; ++z) {
        for (int x = -kFar; x <= kFar; ++x) {
            for (const RoadPtr& road : atlas.roads(x, z)) {
                // Every region lists the same road; its first point says which of them counts it.
                const RoadPoint& first = road->points.front();
                if (for_cars(road->kind) && region(first.x) == x && region(first.z) == z) {
                    for (const RoadPoint& p : road->points) {
                        near[{cell(p.x), cell(p.z)}].push_back({all.size(), &p});
                    }
                    all.push_back(road);
                }
            }
        }
    }
    std::vector<std::size_t> group(all.size());
    std::iota(group.begin(), group.end(), std::size_t{0});
    const auto leader = [&](std::size_t i) {
        while (group[i] != i) {
            i = group[i] = group[group[i]];
        }
        return i;
    };
    int ends = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        for (const RoadPoint* end : {&all[i]->points.front(), &all[i]->points.back()}) {
            bool goes_on = false;
            for (int dz = -1; dz <= 1; ++dz) {
                for (int dx = -1; dx <= 1; ++dx) {
                    for (const auto& [other, p] : near[{cell(end->x) + dx, cell(end->z) + dz}]) {
                        if (other != i && std::hypot(p->x - end->x, p->z - end->z) < kTogether) {
                            goes_on = true;
                            CHECK(std::abs(p->height - end->height) < 1);
                            group[leader(i)] = leader(other);
                        }
                    }
                }
            }
            for (const auto& [ox, oz] : {std::pair{2, 0}, {-2, 0}, {0, 2}, {0, -2}}) {
                const std::pair at{region(end->x + ox), region(end->z + oz)};
                const bool on_border = at != std::pair{region(end->x - ox), region(end->z - oz)};
                if (!on_border || !atlas.city(at.first, at.second)) {
                    continue;
                }
                if (at != std::pair{0, 0}) {
                    const auto exits = atlas.exits(at.first, at.second);
                    const double along = ox != 0 ? end->z - at.second * region_size : end->x - at.first * region_size;
                    const bool listed = std::ranges::contains(exits, static_cast<int>(std::floor(along)), &CityExit::line);
                    if (!listed) {
                        std::println("seed {}: city {},{} has no exit at {:.1f} {:.1f}, where a road of kind {} ends", seed, at.first, at.second, end->x, end->z, static_cast<int>(all[i]->kind));
                    }
                    CHECK(listed);
                }
                goes_on = true;
                const auto [known, is_new] = cities.try_emplace(at, i);
                group[leader(i)] = leader(known->second);
            }
            // The capital's own roads end inside its region.
            goes_on = goes_on || (region(end->x) == 0 && region(end->z) == 0);
            if (std::max(std::abs(region(end->x)), std::abs(region(end->z))) >= kFar) {
                continue;
            }
            ++ends;
            if (!goes_on) {
                std::println("seed {}: a road of kind {} stops at {:.0f} {:.0f}", seed, static_cast<int>(all[i]->kind), end->x, end->z);
            }
            CHECK(goes_on);
        }
    }
    std::map<std::size_t, int> sizes;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const RoadPoint& p = all[i]->points.front();
        if (std::max(std::abs(region(p.x)), std::abs(region(p.z))) <= kInner) {
            ++sizes[leader(i)];
        }
    }
    std::println("seed {}: {} ends of roads go on, {} roads in {} networks", seed, ends, all.size(), sizes.size());
    CHECK(sizes.size() == 1);
}

// Where roads meet they do so under the sky, all of them at nearly the same height, and every kind of junction occurs.
void junctions_are_neat(std::uint64_t seed) {
    const Atlas atlas(seed);
    std::map<JointKind, int> seen;
    double steepest_joint = 0;
    int buried = 0;
    for (int z = -kReach; z <= kReach; ++z) {
        for (int x = -kReach; x <= kReach; ++x) {
            for (const Joint& joint : atlas.city(x, z) ? std::vector<Joint>{} : joints_in(atlas, x, z)) {
                ++seen[joint.kind];
                CHECK(joint.reach < 30);
                for (const JointArm& arm : joint.arms) {
                    const RoadPoint& p = arm.road->points[arm.point];
                    if (p.carried == Carried::tunnel) {
                        ++buried;
                        std::println("seed {}: a junction under ground at {:.0f} {:.0f} {:.0f}, land {:.0f}", seed, joint.x, joint.height, joint.z, atlas.ground(joint.x, joint.z));
                    }
                    steepest_joint = std::max(steepest_joint, std::abs(p.height - joint.height));
                }
            }
        }
    }
    std::println("seed {}: {} bends, {} T-junctions, {} forks, {} crossroads, {} roundabouts; heights differ by at most {:.2f}", seed, seen[JointKind::bend], seen[JointKind::tee], seen[JointKind::fork],
                 seen[JointKind::crossroads], seen[JointKind::roundabout], steepest_joint);
    CHECK(buried == 0);
    CHECK(steepest_joint < 1);  // never a full block
    CHECK(seen[JointKind::tee] > 0 && seen[JointKind::crossroads] > 0 && seen[JointKind::roundabout] > 0);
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

// In the finished world the wheels of both lanes of every road find a surface without steps or gaps and nothing in the
// way, through every junction and on over the border into the next region.
void surface_goes_on(const Atlas& atlas, int region_x, int region_z, bool& neat) {
    const auto build = [&](int x, int z) {
        auto world = std::make_unique<World>(x, z);
        generate_region(*world, atlas, atlas.seed());
        return world;
    };
    const std::array worlds{build(region_x, region_z), build(region_x + 1, region_z)};
    const auto world_at = [&](int x, int z) -> const World* {
        const auto found = std::ranges::find_if(worlds, [&](const auto& w) { return x >= w->x0() && x < w->x0() + region_size && z >= w->z0() && z < w->z0() + region_size; });
        return found == worlds.end() ? nullptr : found->get();
    };
    std::vector<RoadPtr> roads = atlas.roads(region_x, region_z);
    std::ranges::copy_if(atlas.roads(region_x + 1, region_z), std::back_inserter(roads), [&](const RoadPtr& road) { return std::ranges::find(roads, road) == roads.end(); });
    int looked = 0, wrong = 0;
    for (const RoadPtr& road : roads) {
        if (!for_cars(road->kind)) {
            continue;
        }
        const double lane = road->kind == RoadKind::freeway ? 4 : road->kind == RoadKind::paved ? 2.2 : 1.25;
        for (const double side : {-lane, lane}) {
            double before = -1;
            for (const RoadPoint& p : road->points) {
                const int x = static_cast<int>(std::floor(p.x - p.along_z * side)), z = static_cast<int>(std::floor(p.z + p.along_x * side)), y = static_cast<int>(p.height);
                const World* world = world_at(x, z);
                if (world == nullptr || atlas.city(static_cast<int>(std::floor(p.x / region_size)), static_cast<int>(std::floor(p.z / region_size)))) {
                    before = -1;
                    continue;
                }
                const auto name = [&](int up) {
                    std::string_view state = world->palette().states()[world->get(x, up, z)];
                    constexpr std::string_view kPrefix = "minecraft:";
                    state.remove_prefix(state.starts_with(kPrefix) ? kPrefix.size() : 0);
                    return state;
                };
                // The highest thing a wheel can stand on near the road's own height.
                double top = -1;
                for (int k = 2; k >= -2 && top < 0; --k) {
                    const std::string_view block = name(y + k);
                    top = block == "air" ? -1 : y + k + (block.contains("_slab[type=bottom") ? 0.5 : block.starts_with("snow[") ? 0.1 : 1.0);
                }
                ++looked;
                const bool free = name(y + 3) == "air" && name(y + 4) == "air";
                if (top < 0 || !free || std::abs(top - y - 1) > 1.01 || (before > 0 && std::abs(top - before) > 1.01)) {
                    if (++wrong <= 12) {
                        std::println("region {},{}: a wheel on a road of kind {} meets {} at {} {} {} (road {:.1f}, before {:.1f}, now {:.1f})", region_x, region_z, static_cast<int>(road->kind), name(y + 1), x, y, z, p.height, before, top);
                    }
                }
                before = top;
            }
        }
    }
    std::println("region {},{} and its neighbour: {} of {} places on roads are not neat", region_x, region_z, wrong, looked);
    CHECK(looked > 1000);
    neat = neat && wrong == 0;
}

}  // namespace

int main() {
    for (const std::uint64_t seed : kSeeds) {
        neighbours_agree(seed);
        network_holds(seed);
        exits_go_on(seed);
        roads_never_end(seed);
        junctions_are_neat(seed);
    }
    const Atlas atlas(1);
    bool neat = true;
    surface_goes_on(atlas, 1, 0, neat);
    surface_goes_on(atlas, -3, -4, neat);
    surface_goes_on(atlas, 0, 1, neat);
    surface_goes_on(atlas, 1, 3, neat);
    CHECK(neat);
    ramps_are_open(atlas, -4, -1);  // the paved road is a bridge where the ramps meet it
    ramps_are_open(atlas, 5, 0);    // and here it passes below
}
