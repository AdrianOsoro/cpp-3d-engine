// The simulation on its own, with a stand-in for the server: a flat answer to every question about the ground.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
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
    double total_speed = 0, longest_wait = 0, height_error = 0, nose_error = 0, least_along = 1;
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
                const Pose under = lane.path.at(v.front - kind.length / 2);
                height_error = std::max(height_error, std::abs(b.vehicle.middle.y - under.at.y));
                nose_error = std::max(nose_error, std::hypot(nose_x - on_lane.at.x, nose_z - on_lane.at.z));
                least_along = std::min(least_along, b.vehicle.along_x * under.along_x + b.vehicle.along_z * under.along_z);
            }
            CHECK(v.speed <= kind.top_speed + 1e-9);
            total_speed += v.speed;
            longest_wait = std::max(longest_wait, v.patience);
            ++samples;
        }
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / kSteps;
    std::println("{}: {}; {} kinds of vehicle, mean speed {:.1f}, longest wait {:.0f} s, longest step {:.2f}, {:.2f} ms a step", place.name, run.life.summary(), kinds.size(),
                 samples == 0 ? 0 : total_speed / static_cast<double>(samples), longest_wait, run.server.longest_step, ms);
    std::println("    at most {:.2f} above or below the road, {:.2f} beside the lane, {:.0f} degrees off its direction", height_error, nose_error, std::acos(std::min(1.0, least_along)) * 57.3);
    CHECK(overlaps == 0);
    // Between its axles a road may rise or dip by about half a block; in a sharp bend the nose swings out a little.
    CHECK(height_error < 0.65);
    CHECK(nose_error < 0.75);
    CHECK(least_along > 0.9);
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

// A square with a wall across it that has one gap, and a pond.
void people_find_their_way_across_a_square() {
    Commons square(100, 200, 30, 20, 70);
    for (int cell = 0; cell < square.size(); ++cell) {
        const GroundQuestion q = square.question(cell);
        const int x = q.x - 100, z = q.z - 200;
        const bool wall = x == 15 && z != 17, pond = x > 20 && x < 25 && z > 3 && z < 9;
        square.hear(cell, {pond ? GroundKind::water : wall ? GroundKind::none : GroundKind::ground, 70, 0, true, "stone"}, z == 0);
    }
    square.finish();
    CHECK(square.open().size() == 30 * 20 - 19 - 4 * 5 - 29);  // walls, water and the road along the edge
    const std::optional<Path> way = square.way(square.cell_at({101.5, 70, 202.5}), square.cell_at({128.5, 70, 202.5}));
    CHECK(way.has_value());
    CHECK(way->length() > 40 && way->length() < 48);  // by the gap, without zigzags
    for (double s = 0; s < way->length(); s += 0.1) {
        const Spot p = way->at(s).at;
        CHECK(std::abs(p.x - 115.5) > 0.5 || std::abs(p.z - 217.5) < 0.5);
        CHECK(!(p.x > 121 && p.x < 125 && p.z > 204 && p.z < 209));
    }
    CHECK(!square.way(0, square.cell_at({115.5, 70, 205.5})).has_value());
}

void limits_are_read() {
    std::istringstream good("# people\npeople_near 12 # few\n\nships_all 3\n");
    const Limits limits = read_limits(good);
    CHECK(limits.people == 12 && limits.all_ships == 3 && limits.vehicles == Limits{}.vehicles);
    for (const char* bad : {"people 5", "people_near", "people_near -1", "people_near 5 6", "people_near many"}) {
        std::istringstream in(bad);
        CHECK(throws<std::invalid_argument>([&] { read_limits(in); }));
    }
}

// People at work count towards the same limit.
void people_share_one_limit() {
    WorldRun run(1);
    const CitySite city = *run.life.network().atlas().city(2, 0);
    run.life.set_people_at_work(120);
    for (int i = 0; i < 900; ++i) {
        run.step(city.x, city.ground + 1, city.z);
    }
    const int people = run.life.people_near({city.x, 0, city.z}, 1000);
    CHECK(people > 100 && people + 120 <= run.life.limits().people + 2);
}

// Where the next region is not known yet, neither are the junctions on its side. Traffic keeps clear of them, also at the
// moment when they appear.
void unknown_junctions_are_kept_clear() {
    int waiting = 0;
    for (const RegionKey& start : {RegionKey{2, 0}, RegionKey{1, 1}, RegionKey{-2, 1}}) {
        Network network(1);
        const Fleet fleet = make_fleet();
        network.add_region(start);
        Traffic traffic(network, fleet, 1);
        ThingId id = 1;
        for (std::size_t i = 0; i < network.lanes().size(); ++i) {
            const Lane& l = network.lanes()[i];
            if (!l.is_turn() && l.junction < 0) {
                traffic.place(static_cast<int>(i), std::max(l.begin + 20, l.end - 30), static_cast<int>(id % fleet.kinds.size()), id);
                ++id;
            }
        }
        const auto drive = [&](int from, int to) {
            for (int i = from; i < to; ++i) {
                traffic.step(i * 0.1, 0.1, {});
                const auto& all = traffic.vehicles();
                for (std::size_t a = 0; a < all.size(); ++a) {
                    for (std::size_t b = a + 1; b < all.size(); ++b) {
                        CHECK(!touch(traffic.bodies(all[a]).vehicle, traffic.bodies(all[b]).vehicle));
                    }
                }
            }
        };
        drive(0, 300);
        for (const Vehicle& v : traffic.vehicles()) {
            waiting += v.next_turn < 0 && v.speed == 0 ? 1 : 0;
        }
        std::println("region {} {}: {} vehicles on lanes with an unknown end, {} waiting in all", start.first, start.second, traffic.vehicles().size(), waiting);
        for (int x = -1; x <= 1; ++x) {
            for (int z = -1; z <= 1; ++z) {
                network.add_region({start.first + x, start.second + z});
            }
        }
        drive(300, 900);
    }
    CHECK(waiting > 3);
}

// A queue on a street, and one that comes the other way: an ambulance passes between them and touches nobody.
void everyone_makes_way_for_a_siren() {
    Network network(1);
    const Fleet fleet = make_fleet();
    network.add_region({2, 0});
    int tried = 0, drives = 0, passed = 0;
    double with_siren = 0, without = 0;
    for (const bool siren : {true, false}) {
        tried = 0;
        for (const Stretch& s : network.stretches({2, 0})) {
            const Lane& l = network.lanes()[static_cast<std::size_t>(s.lane)];
            if ((l.way != Way::street && l.way != Way::boulevard) || s.from > 0 || l.end - l.begin < 40 || ++tried % 9 != 0) {
                continue;
            }
            Traffic traffic(network, fleet, 1);
            const auto kind = [&](std::string_view name) { return static_cast<int>(std::ranges::find(fleet.kinds, name, &VehicleKind::name) - fleet.kinds.begin()); };
            ThingId id = 1;
            for (const Lane& other : network.lanes()) {
                // Fill the lanes round about.
                if (!other.is_turn() && std::hypot(other.path.at(0).at.x - l.path.at(0).at.x, other.path.at(0).at.z - l.path.at(0).at.z) < 90) {
                    const int lane = static_cast<int>(&other - network.lanes().data());
                    traffic.place(lane, other.begin + 40, kind(id % 3 == 0 ? "bus" : id % 3 == 1 ? "saloon" : "van"), id);
                    ++id;
                }
            }
            for (const double front : {10.5, 11.5}) {
                if (traffic.place(s.lane, l.begin + front, kind("ambulance"), 1000)) {
                    break;
                }
            }
            if (traffic.find(1000) == nullptr) {
                continue;
            }
            traffic.set_urgent(1000, siren);
            const Spot start = traffic.bodies(*traffic.find(1000)).vehicle.middle;
            double farthest = 0;
            for (int i = 0; i < 400; ++i) {
                traffic.step(i * 0.1, 0.1, {});
                const auto& all = traffic.vehicles();
                for (std::size_t a = 0; a < all.size(); ++a) {
                    for (std::size_t b = a + 1; b < all.size(); ++b) {
                        const Body one = traffic.bodies(all[a]).vehicle, two = traffic.bodies(all[b]).vehicle;
                        if (touch(one, two)) {
                            const auto about = [&](const Vehicle& v, const Body& at) {
                                return std::format("{} {} at {:.1f} {:.1f} heading {:.2f} {:.2f}, {:.1f} by {:.1f}, aside {:.2f}, speed {:.1f}, {}", fleet.kinds[static_cast<std::size_t>(v.kind)].name, v.id, at.middle.x, at.middle.z, at.along_x, at.along_z,
                                                   at.length, at.width, v.aside, v.speed, network.lanes()[static_cast<std::size_t>(v.lanes.back())].is_turn() ? "turning" : "in a lane");
                            };
                            std::println(stderr, "after {:.1f} s, siren {}: {} touches {}", i * 0.1, siren, about(all[a], one), about(all[b], two));
                        }
                        CHECK(!touch(one, two));
                    }
                }
                const Vehicle& ambulance = *traffic.find(1000);
                for (const Vehicle& v : all) {
                    passed += v.gives_way && v.speed == 0 && v.lanes.back() == ambulance.lanes.back() && v.front < ambulance.front && v.front > ambulance.front - 0.8 ? 1 : 0;
                }
                const Spot now = traffic.bodies(ambulance).vehicle.middle;
                farthest = std::max(farthest, std::hypot(now.x - start.x, now.z - start.z));
            }
            (siren ? with_siren : without) += farthest;
            if (!siren) {
                continue;
            }
            ++drives;
            // Afterwards everyone returns to the middle of the lane.
            traffic.set_urgent(1000, false);
            for (int i = 400; i < 1200; ++i) {
                traffic.step(i * 0.1, 0.1, {});
            }
            CHECK(std::ranges::count_if(traffic.vehicles(), [](const Vehicle& v) { return std::abs(v.aside) > 0.01 && v.speed > 1; }) == 0);
        }
    }
    std::println("ambulance: {} drives of 40 s, on average {:.0f} blocks away with its siren and {:.0f} without; beside standing vehicles {} times", drives, with_siren / drives, without / drives, passed);
    CHECK(drives >= 5 && with_siren > without * 1.3 && passed > 0);
}

void lanes_can_be_closed_and_vehicles_held() {
    Network network(1);
    const Fleet fleet = make_fleet();
    network.add_region({2, 0});
    Traffic traffic(network, fleet, 1);
    int lane = 0;
    while (network.lanes()[static_cast<std::size_t>(lane)].way != Way::street || network.lanes()[static_cast<std::size_t>(lane)].end < 45) {
        ++lane;
    }
    CHECK(traffic.place(lane, 10, 0, 1).has_value());
    const int works = traffic.close_lane(lane, 25, 30);
    for (int i = 0; i < 80; ++i) {
        traffic.step(i * 0.1, 0.1, {});
    }
    CHECK(traffic.find(1)->front < 25 && traffic.find(1)->front > 22 && traffic.find(1)->speed == 0);
    traffic.reopen(works);
    traffic.hold(1, true);
    for (int i = 0; i < 20; ++i) {
        traffic.step(i * 0.1, 0.1, {});
    }
    CHECK(traffic.find(1)->front < 25);
    traffic.hold(1, false);
    for (int i = 0; i < 20; ++i) {
        traffic.step(i * 0.1, 0.1, {});
    }
    CHECK(traffic.find(1)->front > 25);
}

// What part.hpp promises.
class Statue : public Part {
public:
    explicit Statue(Spot at) : at_(at) {}
    const char* name() const override { return "statue"; }
    void step(Scene& scene) override {
        if (!asked && scene.is_built(at_.x, at_.z)) {
            asked = true;
            scene.ask({static_cast<int>(at_.x), static_cast<int>(at_.y), static_cast<int>(at_.z), 2}, 7);
        }
        if (id != 0) {
            scene.orders.where.push_back(id);
        }
        hour = scene.hour;
    }
    void heard(Scene& scene, int tag, const GroundQuestion&, const Ground& ground) override {
        CHECK(tag == 7 && ground.kind == GroundKind::ground && scene.room_for_people(at_));
        id = scene.take_ids(1);
        scene.orders.mobs.push_back({id, "villager", Mind::none, "", at_, 0});
    }
    void found(Scene&, ThingId who, const Whereabouts& place) override { seen = seen || (who == id && place.presence == Presence::there); }
    int people() const override { return id == 0 ? 0 : 1; }
    std::string summary() const override { return "1 statue"; }

    bool asked = false, seen = false;
    ThingId id = 0;
    double hour = 0;

private:
    Spot at_;
};

void parts_are_stepped() {
    WorldRun run(1);
    const CitySite city = *run.life.network().atlas().city(2, 0);
    auto part = std::make_unique<Statue>(Spot{city.x + 20.5, city.ground + 1.0, city.z + 20.5});
    const Statue& statue = *part;
    run.life.add_part(std::move(part));
    for (int i = 0; i < 30; ++i) {
        run.step(city.x, city.ground + 1, city.z);
    }
    CHECK(statue.id != 0 && statue.seen && statue.hour == 12);
    CHECK(run.life.summary().ends_with("1 statue"));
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
        // What has no way of its own, such as a combine with its cutter spread out in a field, may be wider than a lane.
        CHECK(k.wheelbase < k.length && k.width < 2.6 + (k.uses(Way::sea) || k.ways == 0 ? 5 : 0));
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

// Lamps are models laid over a vehicle: by night there are many, each at the very place of a vehicle or its trailer.
void lamps_follow_their_vehicles() {
    WorldRun run(1);
    const CitySite city = *run.life.network().atlas().city(2, 0);
    const Fleet& fleet = run.life.fleet();
    std::map<std::uint16_t, Show> shows;
    for (const VehicleKind& kind : fleet.kinds) {
        for (const Shows* of : {&kind.shows, &kind.trailer_shows}) {
            for (std::size_t i = 0; i < kShows; ++i) {
                if (of->models[i] != kNoModel) {
                    shows.emplace(of->models[i], static_cast<Show>(i));
                }
            }
        }
    }
    std::map<ThingId, Show> lit;
    std::map<Show, int> seen;
    std::size_t most = 0;
    const auto steps = [&](int count, double hour) {
        for (int i = 0; i < count; ++i) {
            run.answers.hour = hour;
            const Orders orders = run.step(city.x, city.ground + 1, city.z);
            for (const ThingId id : orders.remove) {
                lit.erase(id);
            }
            for (const SpawnModel& m : orders.models) {
                if (const auto show = shows.find(m.model); show != shows.end()) {
                    lit.emplace(m.id, show->second);
                    ++seen[show->second];
                }
            }
            most = std::max(most, lit.size());
            // What was laid over a vehicle in this step has yet to glide to where the vehicle is now, so look at the others.
            for (const auto& [id, show] : lit) {
                if (std::ranges::any_of(orders.models, [&](const SpawnModel& m) { return m.id == id; })) {
                    continue;
                }
                const Spot at = run.server.things.at(id);
                double nearest = 1e9;
                for (const Vehicle& v : run.life.traffic().vehicles()) {
                    const Bodies b = run.life.traffic().bodies(v);
                    const Spot place = model_place(fleet.kinds[static_cast<std::size_t>(v.kind)], b.vehicle);
                    nearest = std::min(nearest, std::hypot(place.x - at.x, place.y - at.y, place.z - at.z));
                    if (b.trailer) {
                        nearest = std::min(nearest, std::hypot(b.trailer->middle.x - at.x, b.trailer->middle.y - at.y, b.trailer->middle.z - at.z));
                    }
                }
                CHECK(nearest < 0.02);
            }
        }
    };
    steps(600, 12);
    CHECK(seen[Show::night_lights] == 0 && seen[Show::brake_lights] > 0 && seen[Show::left_signal] + seen[Show::right_signal] > 0);
    steps(300, 22);
    CHECK(seen[Show::night_lights] > 5);
    CHECK(std::ranges::count(lit, Show::night_lights, &std::pair<const ThingId, Show>::second) > 3);
    steps(20, 12);
    CHECK(std::ranges::count(lit, Show::night_lights, &std::pair<const ThingId, Show>::second) == 0);
    std::println("lamps in a city: at most {} at once; {} night lights, {} brake lights, {} signals, {} turned wheels came on", most, seen[Show::night_lights], seen[Show::brake_lights],
                 seen[Show::left_signal] + seen[Show::right_signal], seen[Show::wheels_left] + seen[Show::wheels_right]);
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
    for (const Place& place : {Place{"city centre", city->x, city->z, 35, 80}, Place{"city's edge", city->x + 200, city->z + 130, 15, 15}, Place{"village", village->x, village->z, 4, seed == 1 ? 3 : 0},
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
    people_find_their_way_across_a_square();
    limits_are_read();
    people_share_one_limit();
    unknown_junctions_are_kept_clear();
    everyone_makes_way_for_a_siren();
    lanes_can_be_closed_and_vehicles_held();
    parts_are_stepped();
    lamps_follow_their_vehicles();
    bodies_touch_when_they_should();
    lanes_follow_the_roads();
    vehicles_stop_for_people();
    the_same_seed_gives_the_same_orders();
    every_place_obeys(1);
}
