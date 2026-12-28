// Public services: first the rules of the road that they rely on, then everything they do round a player, with a stand-in
// for the server.
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <format>

#include "check.hpp"
#include "life/life.hpp"
#include "life/places.hpp"
#include "life/services.hpp"
#include "life/traffic.hpp"
#include "metro/layout.hpp"

namespace {

using namespace services;

int every = 1;

int count_overlaps(const Network& network, const Fleet& fleet, const Traffic& traffic, double time) {
    std::vector<std::tuple<ThingId, Body, std::string>> bodies;
    for (const Vehicle& v : traffic.vehicles()) {
        const Bodies b = traffic.bodies(v);
        const std::string name = std::format("{} {} (lane {}{}, {:.1f} aside of {:.1f}, speed {:.1f}{})", fleet.kinds[static_cast<std::size_t>(v.kind)].name, v.id, v.lanes.back(),
                                             network.lanes()[static_cast<std::size_t>(v.lanes.back())].is_turn() ? " turning" : "", v.aside, v.goal_aside, v.speed, v.urgent ? ", urgent" : "");
        bodies.emplace_back(v.id, b.vehicle, name);
        if (b.trailer) {
            bodies.emplace_back(v.id, *b.trailer, name);
        }
    }
    int found = 0;
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        for (std::size_t k = i + 1; k < bodies.size(); ++k) {
            const auto& [one, a, name] = bodies[i];
            const auto& [two, b, other] = bodies[k];
            if (one != two && touch(a, b)) {
                ++found;
                std::println("overlap at {:.1f} s near {:.1f} {:.1f}: {} and {}", time, a.middle.x, a.middle.z, name, other);
            }
        }
    }
    return found;
}

// A city full of traffic without people, in which vehicles are sent about, lanes closed and gates set at random.
void the_road_is_shared(std::uint64_t seed, int wanted, bool eventful) {
    Network network(1);
    const Fleet fleet = make_fleet();
    // With those around it, as a road that ends at an unknown region is a dead end.
    for (int x = 1; x <= 3; ++x) {
        for (int z = -1; z <= 1; ++z) {
            network.add_region({x, z});
        }
    }
    Traffic traffic(network, fleet, seed);
    Rng rng(seed);
    const auto& stretches = network.stretches({2, 0});
    const auto kind_named = [&](std::string_view name) {
        return static_cast<int>(std::ranges::find(fleet.kinds, name, &VehicleKind::name) - fleet.kinds.begin());
    };
    ThingId next = 1;
    const auto place_some = [&](int kind) -> ThingId {
        for (int tries = 0; tries < 60; ++tries) {
            const Stretch& s = rng.of(stretches);
            const Lane& lane = network.lanes()[static_cast<std::size_t>(s.lane)];
            if (fleet.kinds[static_cast<std::size_t>(kind)].uses(lane.way) && traffic.place(s.lane, rng.range(s.from, s.to), kind, next)) {
                return next++;
            }
        }
        return 0;
    };
    const auto anyone = [&] {
        double total = 0;
        for (const VehicleKind& k : fleet.kinds) {
            total += k.uses(Way::street) || k.uses(Way::boulevard) ? k.weight : 0;
        }
        double pick = rng.unit() * total;
        for (std::size_t i = 0; i < fleet.kinds.size(); ++i) {
            pick -= fleet.kinds[i].uses(Way::street) || fleet.kinds[i].uses(Way::boulevard) ? fleet.kinds[i].weight : 0;
            if (pick < 0) {
                return static_cast<int>(i);
            }
        }
        return 0;
    };
    for (int i = 0; i < wanted; ++i) {
        place_some(anyone());
    }
    const auto count = traffic.vehicles().size();
    struct Run {
        ThingId id;
        double since, arrived;
    };
    std::vector<Run> runs;
    std::vector<std::pair<int, double>> closed;
    std::vector<std::pair<int, double>> gates;
    int overlaps = 0, sent = 0, arrived = 0, shut = 0, abandoned = 0, passed = 0, badly = 0;
    double longest = 0, total_time = 0;
    constexpr int kSteps = 9000;
    for (int i = 0; i < kSteps; ++i) {
        const double time = i * 0.1;
        // Whoever leaves the city is replaced by someone who comes.
        for (std::size_t n = traffic.vehicles().size(); n-- > 0;) {
            const Vehicle& v = traffic.vehicles()[n];
            const Spot at = traffic.bodies(v).vehicle.middle;
            constexpr double kMiddle = 2.5 * region_size, kFar = 330;
            if (std::max(std::abs(at.x - kMiddle), std::abs(at.z - 0.5 * region_size)) > kFar && std::ranges::none_of(runs, [&](const Run& r) { return r.id == v.id; })) {
                traffic.remove(n);
                place_some(anyone());
            }
        }
        const bool calm = !eventful || i > kSteps - 2000;  // at the end everything has to come to rest
        if (!calm && i % 40 == 0 && runs.size() < 5) {
            const int kind = kind_named(rng.chance(0.5) ? "police car" : "ambulance");
            const Stretch& goal = rng.of(stretches);
            const Lane& lane = network.lanes()[static_cast<std::size_t>(goal.lane)];
            const VehicleKind& k = fleet.kinds[static_cast<std::size_t>(kind)];
            const double at = goal.to - 3;
            if (at > lane.begin + 16 && at < lane.end - 12 && (lane.number > 0 || (lane.way != Way::boulevard && lane.way != Way::freeway))) {
                if (const ThingId id = place_some(kind)) {
                    if (traffic.send(id, {goal.lane, at, traffic.room_beside(goal.lane, k.width)})) {
                        traffic.hurry(id, rng.chance(0.7), 1.35);
                        runs.push_back({id, time, -1});
                        ++sent;
                    }
                }
            }
        }
        std::erase_if(runs, [&](Run& r) {
            const Vehicle* v = traffic.find(r.id);
            CHECK(v != nullptr);
            if (r.arrived < 0 && v->standing) {
                CHECK(std::abs(v->front - v->halt->at) < 0.2);
                badly += std::abs(v->aside - v->halt->aside) > 0.3 ? 1 : 0;
                ++arrived;
                r.arrived = time;
                total_time += time - r.since;
                longest = std::max(longest, time - r.since);
                traffic.hurry(r.id, false, 1);
            }
            if ((r.arrived >= 0 && time > r.arrived + 15) || calm || time > r.since + 240) {
                abandoned += r.arrived < 0 ? 1 : 0;
                traffic.hurry(r.id, false, 1);
                traffic.let_go(r.id);
                return true;
            }
            return false;
        });
        if (!calm && i % 100 == 50 && closed.size() < 6) {
            const Stretch& s = rng.of(stretches);
            const double from = s.from + rng.range(0, 6), to = from + rng.range(6, 10);
            if (const auto id = traffic.close_lane(s.lane, from, to, rng.chance(0.5) ? -4 : -2.2, {})) {
                closed.emplace_back(*id, time + 60);
            }
        }
        std::erase_if(closed, [&](const auto& c) {
            if (time > c.second || calm) {
                shut += traffic.is_shut(c.first) ? 1 : 0;
                traffic.open_lane(c.first);
                return true;
            }
            return false;
        });
        if (!calm && i % 300 == 150) {
            const Stretch& s = rng.of(stretches);
            if (const auto id = traffic.set_gate(s.lane, s.to, 3)) {
                gates.emplace_back(*id, time + 50);
            }
        }
        std::erase_if(gates, [&](const auto& g) {
            if (time > g.second || calm) {
                passed += static_cast<int>(std::ranges::find(traffic.gates(), g.first, &Gate::id)->passed.size());
                traffic.remove_gate(g.first);
                return true;
            }
            return false;
        });
        traffic.step(time, 0.1, {});
        overlaps += overlaps < 20 && i % every == 0 ? count_overlaps(network, fleet, traffic, time) : 0;
        // Nobody drives through what is closed.
        for (const Closure& c : traffic.closures()) {
            if (c.state != Closure::State::shut) {
                continue;
            }
            for (double s = c.from; s <= c.to; s += 1) {
                const Pose pose = network.lanes()[static_cast<std::size_t>(c.lane)].path.at(s);
                const double half = c.pass < -3 ? 1.2 : 0.3;
                const Body works{pose.at, pose.along_x, pose.along_z, 0, 0.5, 2 * half};
                for (const Vehicle& v : traffic.vehicles()) {
                    if (touch(traffic.bodies(v).vehicle, works)) {
                        std::println("{:.1f} s: {} drives through closure {} at {:.1f}", time, v.id, c.id, s);
                        ++overlaps;
                    }
                }
            }
        }
    }
    int stuck = 0;
    for (const Vehicle& v : traffic.vehicles()) {
        stuck += v.patience > 60 ? 1 : 0;
        if (v.patience > 60) {
            const Pose p = network.lanes()[static_cast<std::size_t>(v.lanes.back())].path.at(v.front);
            std::println("stuck for {:.0f} s: {} {} at {:.1f} {:.1f}, {:.1f} aside of {:.1f}, {} to the lane's end, may cross {}", v.patience, fleet.kinds[static_cast<std::size_t>(v.kind)].name, v.id, p.at.x, p.at.z, v.aside, v.goal_aside,
                         network.lanes()[static_cast<std::size_t>(v.lanes.back())].end - v.front, v.may_cross);
        }
        CHECK(!v.urgent);
    }
    std::println("seed {}: {} vehicles; {} sent, {} arrived in {:.0f} s on average, {:.0f} at most, {} of them not at the kerb, {} given up; {} lanes were shut; {} stopped at gates; {} stuck at the end; {} overlaps", seed, count, sent, arrived,
                 total_time / std::max(1, arrived), longest, badly, abandoned, shut, passed, stuck, overlaps);
    CHECK(overlaps == 0);
    CHECK(traffic.closures().empty() && traffic.gates().empty());
    CHECK(stuck == 0);
    CHECK(badly * 5 <= arrived);
    CHECK(arrived > sent * 3 / 4);
}

// ---- Everything that services do ----

// Remembers what exists and refuses what the plugin would refuse. Between the streets stand houses, and some parks.
class FakeCity {
public:
    explicit FakeCity(const Life& life) : life_(life) {}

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
            CHECK(things.emplace(m.id, m.at).second);
            answers.mobs.push_back(true);
        }
        for (const Step& s : orders.steps) {
            CHECK(things.contains(s.id));
            CHECK(std::isfinite(s.to.x) && std::isfinite(s.to.y) && std::isfinite(s.to.z) && std::isfinite(s.yaw) && std::isfinite(s.pitch));
            Spot& before = things.at(s.id);
            const double length = std::hypot(before.x - s.to.x, before.z - s.to.z);
            if (length > longest_step) {
                longest_step = length;
            }
            before = s.to;
            answers.steps.push_back(true);
        }
        for (const Walk& w : orders.walks) {
            things.at(w.id) = w.to;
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
        const auto site = life_.network().atlas().city(region_of(q.x, q.z).first, region_of(q.x, q.z).second);
        if (!site || std::max(std::abs(q.x - site->x), std::abs(q.z - site->z)) > 200) {
            return {GroundKind::ground, static_cast<float>(q.y), 0, true, "stone_bricks"};
        }
        const int lx = q.x & 511, lz = q.z & 511;
        const auto from_street = [](int at) {
            const int line = std::clamp((at + streets::spacing / 2) / streets::spacing * streets::spacing, streets::first, streets::last);
            return std::abs(at - line) - (streets::is_boulevard(line) ? 9 : 0);
        };
        constexpr int kWall = 11;
        const std::uint64_t dice = hash_at(5, lx / 64, 0, lz / 64);
        const bool inside = from_street(lx) > kWall && from_street(lz) > kWall;
        const float floor = static_cast<float>(site->ground + 1);
        if (inside && is_park(*site, q)) {
            return {GroundKind::ground, floor, 0, true, "grass_block"};
        }
        if (inside) {
            const float roof = floor + 6 + static_cast<float>(dice / 7 % 30);
            return q.reach == 0 ? Ground{GroundKind::ground, roof, 0, true, "stone"} : Ground{GroundKind::none, 0, 0, false, ""};
        }
        return {GroundKind::ground, floor, 0, true, "smooth_stone"};
    }

    bool is_park(const CitySite& site, const GroundQuestion& q) const {
        const auto [entry, is_new] = parks_.try_emplace(region_of(q.x, q.z));
        if (is_new) {
            for (const metro::CityBlock& block : metro::city_blocks(site, life_.network().atlas().seed())) {
                if (block.use == metro::BlockUse::park) {
                    entry->second.push_back(block.plot);
                }
            }
        }
        return std::ranges::any_of(entry->second, [&](const metro::Plot& p) { return q.x >= p.x0 && q.x <= p.x1 && q.z >= p.z0 && q.z <= p.z1; });
    }

    const Life& life_;
    mutable std::map<RegionKey, std::vector<metro::Plot>> parks_;
};

struct CityRun {
    Life life;
    FakeCity server;
    Answers answers;
    std::vector<Viewer> viewers;
    int overlaps = 0;

    explicit CityRun(std::uint64_t seed) : life(seed), server(life) { answers.hour = 8.5; }
    Services& services() { return dynamic_cast<Services&>(*life.part("services")); }

    Orders step() {
        const Orders orders = life.step(answers);
        const double hour = answers.hour;
        answers = server.carry_out(orders, viewers);
        answers.hour = hour;
        return orders;
    }

    // The rules that hold at every moment.
    void check_road() {
        if (overlaps > 10) {
            return;
        }
        overlaps += count_overlaps(life.network(), life.fleet(), life.traffic(), life.time());
        for (const Body& thing : services().road_things()) {
            for (const Vehicle& v : life.traffic().vehicles()) {
                if (touch(life.traffic().bodies(v).vehicle, thing)) {
                    ++overlaps;
                    std::println("{:.1f} s: {} {} drives into something on the road at {:.1f} {:.1f}; {}", life.time(), life.fleet().kinds[static_cast<std::size_t>(v.kind)].name, v.id, thing.middle.x, thing.middle.z,
                                 services().summary());
                }
            }
        }
    }
};

Spot find_cold_road(const Atlas& atlas) {
    for (int r = 1; r < 14; ++r) {
        for (int x = -r; x <= r; ++x) {
            for (int z = -r; z <= r; ++z) {
                const auto site = std::max(std::abs(x), std::abs(z)) == r ? atlas.city(x, z) : std::nullopt;
                if (site && atlas.climate(site->x, site->z) == Climate::cold) {
                    return {static_cast<double>(site->x) + 20, site->ground + 1.0, static_cast<double>(site->z) + 20};
                }
            }
        }
    }
    return {};
}

// Each thing that can happen is asked for by name, and has to go well at least once in a few places.
void everything_happens(std::uint64_t seed, std::optional<Happening> only_this) {
    const Atlas atlas(seed);
    std::optional<CitySite> city;
    for (int r = 1; r < 8 && !city; ++r) {
        for (int k = 0; k < 4 && !city; ++k) {
            city = atlas.city(r, k);
        }
    }
    const Spot cold = find_cold_road(atlas);
    const std::shared_ptr<const Highway> road = atlas.roads(1, 0).front();
    const RoadPoint& freeway = road->points[road->points.size() * 3 / 5];
    int failed = 0;
    for (int k = 0; k < kHappenings; ++k) {
        const auto what = static_cast<Happening>(k);
        if (only_this && what != *only_this) {
            continue;
        }
        const bool old = what == Happening::mounted_patrol || what == Happening::cart_check;
        if (what == Happening::snow_plough && cold.y == 0) {
            std::println("  no cold city to try the {} in", name_of(what));
            continue;
        }
        std::vector<Spot> places;
        const double ground = city->ground + 1;
        for (const auto& [x, z] : {std::pair{14.5, 20.0}, std::pair{70.0, 72.0}, std::pair{-52.0, -57.0}, std::pair{-120.0, 14.0}}) {
            places.push_back({city->x + x, ground, city->z + z});
        }
        if (old) {
            places = {{240, atlas.ground(240, 322) + 1, 322}, {250, atlas.ground(250, 260) + 1, 260}};
        } else if (what == Happening::snow_plough) {
            places = {cold};
        } else if (likelihood(what, Setting::country, Climate::mild, 12) > 0) {
            places[3] = {freeway.x + 16, freeway.height + 1, freeway.z};
        }
        int begun = 0, good = 0, most_people = 0, most_things = 0, stuck = 0, overlaps = 0;
        double lasted = 0;
        std::string places_text;
        for (const Spot& at : places) {
            CityRun run(seed);
            run.viewers = {{"walker", at, 0, 0}};
            run.services().set_director(false);
            run.answers.hour = what == Happening::road_sweeper ? 5 : 8.5;
            constexpr int kWarmUp = 150, kLongest = 4400;
            for (int i = 0; i < kWarmUp; ++i) {
                run.step();
            }
            run.services().request(what);
            int i = 0;
            for (; i < kLongest; ++i) {
                run.step();
                run.check_road();
                most_people = std::max(most_people, run.services().people());
                most_things = std::max(most_things, run.services().things());
                if (run.services().history().empty() ? i > 300 : run.services().under_way() == 0) {
                    break;
                }
            }
            overlaps += run.overlaps;
            if (!run.services().history().empty()) {
                const Services::Report& report = run.services().history().front();
                CHECK(report.what == what);
                CHECK(run.services().under_way() == 0);
                CHECK(report.ended > 0);
                ++begun;
                good += report.success ? 1 : 0;
                lasted += report.ended - report.started;
                places_text += std::format(" {}{:.0f}s", report.success ? "" : "FAILED ", report.ended - report.started);
            } else {
                places_text += " -";
            }
            CHECK(run.life.traffic().closures().empty() && run.life.traffic().gates().empty());
            CHECK(run.services().people() == 0 && run.services().things() == 0);
            // Whoever had to wait gets away.
            for (int n = 0; n < 600; ++n) {
                run.step();
                run.check_road();
            }
            for (const Vehicle& v : run.life.traffic().vehicles()) {
                if (v.patience > 60) {
                    const Lane& l = run.life.network().lanes()[static_cast<std::size_t>(v.lanes.back())];
                    const Spot at = l.path.at(v.front).at;
                    std::println("    stuck for {:.0f} s after {}: {} {} at {:.0f} {:.0f}, {:.1f} to the end of lane {}, {:.1f} aside of {:.1f}, may cross {}, next turn {}, way {}", v.patience, name_of(what),
                                 run.life.fleet().kinds[static_cast<std::size_t>(v.kind)].name, v.id, at.x, at.z, l.end - v.front, v.lanes.back(), v.aside, v.goal_aside, v.may_cross, v.next_turn, static_cast<int>(l.way));
                }
                stuck += v.patience > 60 ? 1 : 0;
                CHECK(!v.urgent && !v.halt);
            }
            run.viewers.clear();
            for (int n = 0; n < 5; ++n) {
                run.step();
            }
            CHECK(run.server.things.empty());
        }
        std::println("  {}: {} of {} went well in {} places, {:.0f} s on average, at most {} people and {} things;{}", name_of(what), good, begun, places.size(), lasted / std::max(1, begun), most_people, most_things, places_text);
        failed += good == 0 || stuck > 0 || overlaps > 0 ? 1 : 0;
    }
    CHECK(failed == 0);
}

// Left to itself, with a player who walks about for a day: calm most of the time, never too much at once.
std::vector<Services::Report> a_day_in_the_city(std::uint64_t seed, int steps, bool checked) {
    CityRun run(seed);
    const Atlas& atlas = run.life.network().atlas();
    std::optional<CitySite> city;
    for (int r = 1; r < 8 && !city; ++r) {
        city = atlas.city(r, 0);
    }
    int most_big = 0, most_people = 0, busy = 0;
    const ServiceLimits limits;
    for (int i = 0; i < steps; ++i) {
        // Round and round a few blocks.
        constexpr double kSide = 128;
        const double walked = std::fmod(i * 0.15, 4 * kSide), along = std::fmod(walked, kSide);
        const int side = static_cast<int>(walked / kSide);
        const double x = side == 0 ? along : side == 1 ? kSide : side == 2 ? kSide - along : 0, z = side == 0 ? 0 : side == 1 ? along : side == 2 ? kSide : kSide - along;
        const Spot at{city->x - 58 + x, city->ground + 1.0, city->z - 58 + z};
        run.viewers = {{"walker", at, 0, 0}, {"friend", {at.x + 30, at.y, at.z + 9}, 0, 0}};
        run.step();
        if (checked) {
            run.check_road();
        }
        run.answers.hour = std::fmod(run.answers.hour + 24.0 / 12000, 24.0);
        const Services& services = run.services();
        most_big = std::max(most_big, services.big_ones_near(at));
        most_people = std::max(most_people, services.people());
        busy += services.big_ones_near(at) > 0 ? 1 : 0;
        CHECK(services.people() <= limits.all_people && services.things() <= limits.all_things + 30);
    }
    CHECK(run.overlaps == 0);
    CHECK(most_big <= limits.big_near);
    const auto& history = run.services().history();
    if (checked) {
        std::map<std::string_view, std::pair<int, int>> counts;
        for (const Services::Report& r : history) {
            counts[name_of(r.what)].first += 1;
            counts[name_of(r.what)].second += r.success || r.ended == 0 ? 1 : 0;
        }
        std::print("  {:.0f} minutes: {} things happened, at most {} big ones and {} people at once, something big {}% of the time;", steps / 600.0, history.size(), most_big, most_people, 100 * busy / steps);
        for (const auto& [name, count] : counts) {
            std::print(" {} {}/{},", name, count.second, count.first);
        }
        std::println("");
        CHECK(history.size() >= static_cast<std::size_t>(steps / 1500));
        CHECK(counts.size() >= 6);
    }
    return history;
}

void the_same_seed_gives_the_same_events() {
    const auto one = a_day_in_the_city(3, 2500, false), two = a_day_in_the_city(3, 2500, false), other = a_day_in_the_city(4, 2500, false);
    const auto same = [](const auto& a, const auto& b) {
        return std::ranges::equal(a, b, [](const Services::Report& x, const Services::Report& y) { return x.what == y.what && x.started == y.started && x.ended == y.ended && x.at == y.at && x.success == y.success; });
    };
    CHECK(!one.empty());
    CHECK(same(one, two));
    CHECK(!same(one, other));
}

void names_are_known() {
    for (int k = 0; k < kHappenings; ++k) {
        const auto what = static_cast<Happening>(k);
        CHECK(happening_named(name_of(what)) == what);
    }
    CHECK(!happening_named("nothing"));
}

}  // namespace

// `road SEED COUNT 0|1`, `NAME [SEED]` or `day SEED STEPS` try only that.
int main(int argc, char** argv) {
    if (argc > 1) {
        const std::string what = argv[1];
        const std::uint64_t seed = argc > 2 ? std::stoull(argv[2]) : 1;
        if (what == "road") {
            every = 10;
            the_road_is_shared(seed, std::stoi(argv[3]), argv[4][0] == '1');
        } else if (what == "day") {
            a_day_in_the_city(seed, std::stoi(argv[3]), true);
        } else {
            everything_happens(seed, what == "all" ? std::nullopt : happening_named(what));
        }
        return 0;
    }
    names_are_known();
    for (const std::uint64_t seed : {1U, 2U, 3U}) {
        the_road_is_shared(seed, 130, true);
    }
    everything_happens(1, std::nullopt);
    the_same_seed_gives_the_same_events();
    a_day_in_the_city(1, 9000, true);
}
