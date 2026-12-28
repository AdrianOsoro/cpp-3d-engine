// The simulation on its own, with a stand-in for the server: a flat answer to every question about the ground.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <string>

#include "check.hpp"
#include "life/life.hpp"
#include "life/places.hpp"

namespace {

// Remembers what exists, like the plugin, and refuses what the plugin would refuse.
class FakeServer {
public:
    explicit FakeServer(const Life& life) : life_(life) {}

    Answers carry_out(const Orders& orders, std::vector<Viewer> viewers) {
        Answers answers;
        answers.viewers = std::move(viewers);
        for (const GroundQuestion& q : orders.questions) {
            answers.grounds.push_back(ground(q));
        }
        for (const ThingId id : orders.remove) {
            CHECK(things.erase(id) == 1);
        }
        for (const SpawnModel& m : orders.models) {
            CHECK(m.model < life_.fleet().models.size());
            CHECK(things.emplace(m.id, m.at).second);
            answers.models.push_back(true);
        }
        for (const SpawnMob& m : orders.mobs) {
            if (const auto ride = m.options.find("ride="); ride != std::string::npos) {
                CHECK(things.contains(static_cast<ThingId>(std::stoul(m.options.substr(ride + 5)))));
            }
            CHECK(things.emplace(m.id, m.at).second);
            answers.mobs.push_back(true);
        }
        for (const Step& s : orders.steps) {
            CHECK(things.contains(s.id));
            CHECK(std::isfinite(s.to.x) && std::isfinite(s.to.y) && std::isfinite(s.to.z) && std::isfinite(s.yaw) && std::isfinite(s.pitch));
            // Nothing jumps: the fastest car covers two blocks in a step, and what turns swings a little further.
            const Spot& before = things.at(s.id);
            longest_step = std::max(longest_step, std::hypot(before.x - s.to.x, before.z - s.to.z));
            things.at(s.id) = s.to;
            answers.steps.push_back(true);
        }
        for (const Walk& w : orders.walks) {
            CHECK(things.contains(w.id));
            things.at(w.id) = w.to;  // it arrives at once
            answers.walks.push_back(true);
        }
        for (const ThingId id : orders.where) {
            answers.places.push_back({things.contains(id) ? Presence::there : Presence::gone, things.contains(id) ? things.at(id) : Spot{}});
        }
        return answers;
    }

    std::map<ThingId, Spot> things;
    double longest_step = 0;

private:
    Ground ground(const GroundQuestion& q) const {
        const double land = life_.network().atlas().ground(q.x + 0.5, q.z + 0.5);
        if (land < 60) {
            return {GroundKind::water, 64, static_cast<int>(64 - land), true, "water"};
        }
        return {GroundKind::ground, static_cast<float>(q.y), 0, true, "grass_block"};
    }

    const Life& life_;
};

struct WorldRun {
    Life life;
    FakeServer server;
    Answers answers;
    explicit WorldRun(std::uint64_t seed) : life(seed), server(life) {}
    Orders step(double x, double y, double z) {
        const Orders orders = life.step(answers);
        answers = server.carry_out(orders, {{"walker", {x, y, z}, 0, 0}});
        return orders;
    }
};

std::vector<std::pair<std::string, Body>> all_bodies(const Life& life) {
    std::vector<std::pair<std::string, Body>> out;
    for (const Vehicle& v : life.traffic().vehicles()) {
        const Bodies b = life.traffic().bodies(v);
        const std::string name = life.fleet().kinds[static_cast<std::size_t>(v.kind)].name + " " + std::to_string(v.id);
        out.emplace_back(name, b.vehicle);
        if (b.trailer) {
            out.emplace_back(name, *b.trailer);
        }
    }
    return out;
}

int count_overlaps(const Life& life, double margin) {
    const auto bodies = all_bodies(life);
    int found = 0;
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        for (std::size_t k = i + 1; k < bodies.size(); ++k) {
            if (bodies[i].first != bodies[k].first && touch(bodies[i].second, bodies[k].second, margin)) {
                ++found;
                std::println("overlap at {:.1f} s: {} and {} near {:.1f} {:.1f} {:.1f}", life.time(), bodies[i].first, bodies[k].first, bodies[i].second.middle.x, bodies[i].second.middle.y, bodies[i].second.middle.z);
            }
        }
    }
    return found;
}

struct Place {
    const char* name;
    double x, z;
    int least_vehicles, least_walkers;
};

// Follows a player who stands, for minutes; checks every rule in every step.
void traffic_obeys(const Place& place, std::uint64_t seed) {
    WorldRun run(seed);
    const double y = run.life.network().atlas().ground(place.x, place.z) + 1;
    int overlaps = 0;
    double total_speed = 0, longest_wait = 0;
    long samples = 0;
    std::set<std::string> kinds;
    const auto start = std::chrono::steady_clock::now();
    constexpr int kSteps = 3000;
    for (int i = 0; i < kSteps; ++i) {
        run.step(place.x, y + 30, place.z);
        overlaps += overlaps < 20 ? count_overlaps(run.life, 0) : 0;
        for (const Vehicle& v : run.life.traffic().vehicles()) {
            const Bodies b = run.life.traffic().bodies(v);
            const Lane& lane = run.life.network().lanes()[static_cast<std::size_t>(v.lanes.back())];
            const VehicleKind& kind = run.life.fleet().kinds[static_cast<std::size_t>(v.kind)];
            kinds.insert(kind.name);
            // Its front bumper is over its lane, at the height of the road, facing along it.
            const Pose on_lane = lane.path.at(v.front);
            const double nose_x = b.vehicle.middle.x + b.vehicle.along_x * kind.length / 2, nose_z = b.vehicle.middle.z + b.vehicle.along_z * kind.length / 2;
            if (!lane.is_turn() && v.lanes.size() == 1) {
                CHECK(std::abs(b.vehicle.middle.y - lane.path.at(v.front - kind.length / 2).at.y) < 0.5);
                CHECK(std::hypot(nose_x - on_lane.at.x, nose_z - on_lane.at.z) < 0.6);
                CHECK(b.vehicle.along_x * on_lane.along_x + b.vehicle.along_z * on_lane.along_z > 0.9);
            }
            CHECK(v.speed <= kind.top_speed + 1e-9);
            total_speed += v.speed;
            longest_wait = std::max(longest_wait, v.patience);
            if (std::getenv("WHY") != nullptr && std::abs(v.patience - 60) < 0.05) {
                std::println("{} {} waits at {:.1f} {:.1f}, {} on lane {} ({} way {}), {:.1f} before its end, next turn {} bend {:.0f}, may cross {}", kind.name, v.id, on_lane.at.x, on_lane.at.z, i, v.lanes.back(), lane.is_turn() ? "turn" : "road",
                             static_cast<int>(lane.way), lane.end - v.front, v.next_turn, v.next_turn >= 0 ? run.life.network().lanes()[static_cast<std::size_t>(v.next_turn)].bend : 0, v.may_cross);
                for (const auto& [id, at] : run.server.things) {
                    if (std::hypot(at.x - on_lane.at.x, at.z - on_lane.at.z) < 5) {
                        std::println("   near it: {} at {:.1f} {:.1f}", id, at.x, at.z);
                    }
                }
            }
            ++samples;
        }
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / kSteps;
    std::println("{}: {}; {} kinds of vehicle, mean speed {:.1f}, longest wait {:.0f} s, longest step {:.2f}, {:.2f} ms a step", place.name, run.life.summary(), kinds.size(),
                 samples == 0 ? 0 : total_speed / static_cast<double>(samples), longest_wait, run.server.longest_step, ms);
    CHECK(overlaps == 0);
    CHECK(static_cast<int>(run.life.traffic().vehicles().size()) >= place.least_vehicles);
    CHECK(static_cast<int>(run.life.walkers().size()) >= place.least_walkers);
    CHECK(run.server.longest_step < 3);

    // When everyone has left, everything goes.
    for (int i = 0; i < 5; ++i) {
        run.answers.viewers.clear();
        run.answers = run.server.carry_out(run.life.step(run.answers), {});
    }
    CHECK(run.server.things.empty());
}

void lanes_follow_the_roads() {
    Network network(1);
    for (const RegionKey& region : {RegionKey{1, 0}, RegionKey{2, 1}, RegionKey{2, 0}}) {
        network.add_region(region);
    }
    for (const RegionKey& region : {RegionKey{1, 0}, RegionKey{2, 1}}) {
        for (const Stretch& s : network.stretches(region)) {
            const Lane& lane = network.lanes()[static_cast<std::size_t>(s.lane)];
            const Pose pose = lane.path.at(s.from);
            const std::vector<double> offsets = lane.way == Way::freeway ? std::vector<double>{4, 8} : lane.way == Way::dirt ? std::vector<double>{1.25} : std::vector<double>{2.2};
            const double offset = offsets[static_cast<std::size_t>(lane.number)];
            bool follows = false;
            for (const auto& road : network.roads(region)) {
                for (const RoadPoint& p : road->points) {
                    const double away = std::hypot(p.x - pose.at.x, p.z - pose.at.z);
                    // Of the vector from the driver to the road's middle, the part to the left.
                    const double left = (p.x - pose.at.x) * pose.along_z - (p.z - pose.at.z) * pose.along_x;
                    follows = follows || (std::abs(away - offset) < 0.3 && left > 0 && std::abs(p.height + 1 - pose.at.y) < 0.2);
                }
            }
            CHECK(follows);
        }
    }
    // Every lane of the city leads somewhere.
    for (const Stretch& s : network.stretches({2, 0})) {
        CHECK(!network.lanes()[static_cast<std::size_t>(s.lane)].turns.empty());
    }
}

void the_same_seed_gives_the_same_orders() {
    WorldRun a(7), b(7), c(8);
    const CitySite site = *a.life.network().atlas().city(2, 2);
    bool differs = false;
    for (int i = 0; i < 400; ++i) {
        const double x = site.x + i * 0.4;
        const Orders one = a.step(x, site.ground + 1, site.z + 20), two = b.step(x, site.ground + 1, site.z + 20), other = c.step(x, site.ground + 1, site.z + 20);
        CHECK(one.steps.size() == two.steps.size() && one.mobs.size() == two.mobs.size() && one.models.size() == two.models.size());
        for (std::size_t k = 0; k < one.steps.size(); ++k) {
            CHECK(one.steps[k].id == two.steps[k].id && one.steps[k].to == two.steps[k].to && one.steps[k].yaw == two.steps[k].yaw);
        }
        for (std::size_t k = 0; k < one.mobs.size(); ++k) {
            CHECK(one.mobs[k].type == two.mobs[k].type && one.mobs[k].options == two.mobs[k].options);
        }
        differs = differs || one.steps.size() != other.steps.size();
    }
    CHECK(differs);
}

// A person on the road stops the traffic, and nobody is run over.
void vehicles_stop_for_people() {
    Network network(1);
    const Fleet fleet = make_fleet();
    network.add_region({2, 0});
    Traffic traffic(network, fleet, 1);
    int lane = -1;
    for (const Stretch& s : network.stretches({2, 0})) {
        const Lane& l = network.lanes()[static_cast<std::size_t>(s.lane)];
        if (l.way == Way::street && l.end - l.begin > 40) {
            lane = s.lane;
            break;
        }
    }
    CHECK(lane >= 0);
    CHECK(traffic.place(lane, 12, 0, 1).has_value());
    const Spot person = network.lanes()[static_cast<std::size_t>(lane)].path.at(30).at;
    for (int i = 0; i < 100; ++i) {
        traffic.step(i * 0.1, 0.1, {{person}});
    }
    CHECK(traffic.vehicles()[0].speed == 0);
    CHECK(traffic.vehicles()[0].front > 26 && traffic.vehicles()[0].front < 30);
    for (int i = 0; i < 20; ++i) {
        traffic.step(i * 0.1, 0.1, {});
    }
    CHECK(traffic.vehicles()[0].speed > 1);
}

void models_are_within_the_limits() {
    const Fleet fleet = make_fleet();
    CHECK(fleet.models.size() < 1024);
    for (const Model& m : fleet.models) {
        CHECK(!m.parts.empty() && m.parts.size() <= 64);
        for (const ModelPart& p : m.parts) {
            CHECK(p.width > 0 && p.height > 0 && p.length > 0 && p.width <= 32 && p.height <= 32 && p.length <= 32);
            CHECK(std::abs(p.qx * p.qx + p.qy * p.qy + p.qz * p.qz + p.qw * p.qw - 1) < 1e-3);
        }
    }
    for (const VehicleKind& k : fleet.kinds) {
        CHECK(k.wheelbase < k.length && k.width < 2.6 + (k.uses(Way::sea) ? 5 : 0));
    }
}

void bodies_touch_when_they_should() {
    const Body a{{0, 0, 0}, 0, 1, 0, 4, 2};
    CHECK(touch(a, {{1.9, 0, 0}, 0, 1, 0, 4, 2}));
    CHECK(!touch(a, {{2.1, 0, 0}, 0, 1, 0, 4, 2}));
    CHECK(!touch(a, {{0, 5, 0}, 0, 1, 0, 4, 2}));  // on a bridge above
    CHECK(touch(a, {{2.9, 0, 0}, 1, 0, 0, 4, 2}));
    CHECK(!touch(a, {{3.1, 0, 0}, 1, 0, 0, 4, 2}));
}

// The middle and the edge of the nearest city, a village, a freeway and the capital's market.
void every_place_obeys(std::uint64_t seed) {
    const Atlas atlas(seed);
    std::optional<CitySite> city;
    std::optional<Village> village;
    for (int r = 1; r < 8; ++r) {
        for (int k = 0; k < 4; ++k) {
            city = city ? city : atlas.city(r, k);
            village = village ? village : atlas.village(r, k);
        }
    }
    const std::shared_ptr<const Highway> road = atlas.roads(1, 0).front();
    const RoadPoint& freeway = road->points[road->points.size() * 3 / 5];
    for (const Place& place : {Place{"city centre", city->x, city->z, 35, 30}, Place{"city's edge", city->x + 200, city->z + 130, 15, 15}, Place{"village", village->x, village->z, 4, 3},
                               Place{"freeway", freeway.x, freeway.z, 12, 0}, Place{"old town", 240, 322, 3, 15}}) {
        traffic_obeys(place, seed);
    }
}

}  // namespace

// With numbers, tries those seeds instead of the usual one.
int main(int argc, char** argv) {
    if (argc > 1) {
        for (int i = 1; i < argc; ++i) {
            std::println("seed {}", argv[i]);
            every_place_obeys(std::stoull(argv[i]));
        }
        return 0;
    }
    models_are_within_the_limits();
    bodies_touch_when_they_should();
    lanes_follow_the_roads();
    vehicles_stop_for_people();
    the_same_seed_gives_the_same_orders();
    every_place_obeys(1);
}
