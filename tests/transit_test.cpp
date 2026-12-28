// Public transport without a server: timetables, stops, passengers, riders, level crossings, and that nothing jumps,
// leaves its line or touches anything else.
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>

#include "check.hpp"
#include "life/life.hpp"
#include "life/places.hpp"
#include "life/sources.hpp"
#include "life/transit.hpp"

namespace {

using namespace transit;

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// Remembers what exists, like the plugin, and seats players on things.
class FakeServer {
public:
    explicit FakeServer(const Life& life) : life_(life) {}

    Answers carry_out(const Orders& orders, std::vector<Viewer> viewers) {
        Answers answers;
        for (const GroundQuestion& q : orders.questions) {
            const double land = life_.network().atlas().ground(q.x + 0.5, q.z + 0.5);
            answers.grounds.push_back(land < 60 ? Ground{GroundKind::water, 64, static_cast<int>(64 - land), true, "water"} : Ground{GroundKind::ground, static_cast<float>(q.y), 0, true, "grass_block"});
        }
        for (const SetDown& s : orders.set_downs) {
            seated.erase(s.player);
            set_down[s.player] = s;
        }
        for (const ThingId id : orders.remove) {
            CHECK(things.erase(id) == 1);
            last_move.erase(id);
        }
        for (const SpawnModel& m : orders.models) {
            CHECK(m.model < life_.fleet().models.size());
            CHECK(things.emplace(m.id, m.at).second);
            looks[m.id] = life_.fleet().models[m.model].name;
            answers.models.push_back(true);
        }
        for (const SpawnMob& m : orders.mobs) {
            CHECK(things.emplace(m.id, m.at).second);
            looks[m.id] = "somebody";
            answers.mobs.push_back(true);
        }
        std::map<ThingId, Spot> moves;
        for (const Step& s : orders.steps) {
            CHECK(things.contains(s.id));
            const Spot before = things.at(s.id);
            const Spot move{s.to.x - before.x, s.to.y - before.y, s.to.z - before.z};
            const double far = std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
            CHECK(std::isfinite(far) && std::isfinite(s.yaw) && std::isfinite(s.pitch));
            longest[looks[s.id]] = std::max(longest[looks[s.id]], far);
            if (const auto last = last_move.find(s.id); last != last_move.end()) {
                double& worst = unevenness[looks[s.id]];
                worst = std::max(worst, std::hypot(move.x - last->second.x, move.y - last->second.y, move.z - last->second.z));
            }
            moves[s.id] = move;
            things.at(s.id) = s.to;
            answers.steps.push_back(true);
        }
        last_move = std::move(moves);
        for (const Walk& w : orders.walks) {
            things.at(w.id) = w.to;
            answers.walks.push_back(true);
        }
        for (const ThingId id : orders.where) {
            answers.places.push_back({things.contains(id) ? Presence::there : Presence::gone, things.contains(id) ? things.at(id) : Spot{}});
        }
        for (const Seat& s : orders.seats) {
            CHECK(things.contains(s.on));
            seated[s.player] = s.on;
        }
        for (Viewer& v : viewers) {
            if (const auto seat = seated.find(v.name); seat != seated.end()) {
                CHECK(things.contains(seat->second));
                v.at = things.at(seat->second);
            }
        }
        answers.viewers = std::move(viewers);
        answers.hour = hour;
        return answers;
    }

    std::map<ThingId, Spot> things, last_move;
    std::map<ThingId, std::string> looks;
    std::map<std::string, double> longest, unevenness;  // by the model's name: blocks in a step, and the change of that
    std::map<std::string, ThingId> seated;
    std::map<std::string, SetDown> set_down;
    double hour = 8;

private:
    const Life& life_;
};

struct WorldRun {
    Life life;
    FakeServer server;
    Answers answers;
    std::vector<Boarding> wishes;
    explicit WorldRun(std::uint64_t seed, const Limits& limits = {}) : life(seed, limits), server(life) {}
    void step(const std::vector<Viewer>& viewers) {
        answers.boardings = std::exchange(wishes, {});
        const Orders orders = life.step(answers);
        answers = server.carry_out(orders, viewers);
    }
    void step(const Spot& at) { step({{"walker", at, 0, 0}}); }
    const Transit& transit() const { return dynamic_cast<const Transit&>(*std::ranges::find_if(life.parts(), [](const auto& p) { return std::string_view(p->name()) == "transit"; })->get()); }
};

Guide bent_line() {
    // Straight, round a bend of radius 120, straight, and a little uphill.
    Guide g = round_off({{0, 70, 0}, {300, 70, 0}, {300, 76, 400}}, 120);
    return g;
}

void courses_keep_their_limits() {
    const Guide guide = bent_line();
    const Motion motion{1.2, 1.2, 1.6};
    const std::vector<TimedStop> stops{{20, 10, 0}, {250, 15, 1}, {guide.length() - 20, 12, 2}};
    const Course course(guide, {22}, stops, motion);
    double fastest = 0, fastest_in_bend = 0;
    Moment last = course.at(0);
    for (double t = 0.1; t < course.seconds(); t += 0.1) {
        const Moment m = course.at(t);
        CHECK(m.at >= last.at - 1e-9);
        CHECK(std::abs((m.at - last.at) / 0.1 - m.speed) < 0.2);
        CHECK(std::abs(m.speed - last.speed) < 0.13 + 1e-6);
        fastest = std::max(fastest, m.speed);
        if (std::abs(guide.bend_at(m.at, 8)) > 0.007) {
            fastest_in_bend = std::max(fastest_in_bend, m.speed);
        }
        last = m;
    }
    CHECK(fastest <= 22 + 1e-6 && fastest > 15);
    CHECK(fastest_in_bend < std::sqrt(1.6 * 120) + 0.7);
    for (std::size_t i = 0; i < stops.size(); ++i) {
        const Moment m = course.at(course.arrives(i) + 1);
        CHECK(m.stands && m.stop == stops[i].stop && std::abs(m.at - stops[i].at) < 1e-6);
        CHECK(std::abs(m.since - 1) < 1e-6 && std::abs(m.left - (stops[i].seconds - 1)) < 1e-6);
    }
    std::println("a course of {:.0f} blocks takes {:.0f} s, at most {:.1f} blocks/s, {:.1f} in the bend", guide.length(), course.seconds(), fastest, fastest_in_bend);
}

// Every coach stands with both its bogies on the track, and coaches keep their distance from each other.
void coaches_follow_the_curve() {
    const Fleet fleet = make_fleet();
    const Guide guide = bent_line();
    const Consist train = express_train(fleet, 0, 4);
    double worst_gap = 0, least_gap = 1e9, off = 0;
    for (double at = train.length(); at < guide.length() - train.length(); at += 1.7) {
        std::vector<Body> bodies;
        for (const Car& car : train.cars) {
            bodies.push_back(body_on(guide, at, false, car.ahead, car.base, car.length, car.width));
            const Body& b = bodies.back();
            for (const double bogie : {-car.base / 2, car.base / 2}) {
                const Spot p{b.middle.x + b.along_x * bogie, 0, b.middle.z + b.along_z * bogie};
                double nearest = 1e9;
                for (double s = -4; s <= 4; s += 0.25) {
                    nearest = std::min(nearest, flat(guide.at(at + car.ahead + bogie + s), p));
                }
                off = std::max(off, nearest);
            }
        }
        for (std::size_t i = 1; i < bodies.size(); ++i) {
            const double apart = flat(bodies[i].middle, bodies[i - 1].middle) - (bodies[i].length + bodies[i - 1].length) / 2;
            worst_gap = std::max(worst_gap, apart);
            least_gap = std::min(least_gap, apart);
        }
    }
    std::println("coaches: bogies at most {:.3f} off the track, {:.2f} to {:.2f} between them", off, least_gap, worst_gap);
    CHECK(off < 0.15);
    CHECK(least_gap > -0.15 && worst_gap < 1.2);
}

RailPlan pretend_railway(const Spot& start, double ax, double az, double length) {
    RailPlan plan{"Test railway", {}, 4, {"West", 6, 80, 90, 130, 2, 3, 0, 4, 1}, {"East", 6, 80, 90, 130, 2, 3, 0, 4, 1}, 20};
    for (double s = 0; s <= length; s += 1) {
        const double wave = 12 * std::sin(s / 90);
        plan.middle.push_back({start.x + ax * s - az * wave, start.y, start.z + az * s + ax * wave});
    }
    plan.last.track = -4;
    plan.last.platform = -1;
    return plan;
}

// All day long, every pair of trains on the same railway stays apart. Every place is where the line is.
void trains_never_meet(const GuidedLine& line, double until) {
    double least = 1e9;
    for (double t = 0; t < until; t += 0.5) {
        std::vector<std::vector<Body>> trains;
        for (const Run& run : line.runs) {
            const Duty& duty = line.duties[run.duty];
            const Duty::Now now = duty.at(t + run.offset);
            const Trip& trip = duty.trips[now.trip];
            if (line.hidden_ends && now.moment.stands && now.moment.stop < 0) {
                continue;
            }
            trains.emplace_back();
            for (const Car& car : line.consists[run.consist].cars) {
                trains.back().push_back(body_on(trip.course.guide(), now.moment.at, trip.backwards, car.ahead, car.base, car.length, car.width));
            }
        }
        for (std::size_t i = 0; i < trains.size(); ++i) {
            for (std::size_t k = i + 1; k < trains.size(); ++k) {
                for (const Body& a : trains[i]) {
                    for (const Body& b : trains[k]) {
                        least = std::min(least, flat(a.middle, b.middle));
                        if (touch(a, b, 0.3)) {
                            std::println("{}: trains touch at {:.1f} s near {:.0f} {:.0f}", line.name, t, a.middle.x, a.middle.z);
                            CHECK(false);
                        }
                    }
                }
            }
        }
    }
    std::println("{}: {} trains, rounds of {:.0f} s; middles never nearer than {:.1f}", line.name, line.runs.size(), line.duties[0].cycle, least);
}

void trains_keep_apart() {
    const Fleet fleet = make_fleet();
    for (std::uint64_t seed = 1; seed < 12; ++seed) {
        const GuidedLine line = make_railway(fleet, pretend_railway({0, 70, 0}, 1, 0, 700 + 40.0 * static_cast<double>(seed)), seed);
        trains_never_meet(line, line.duties[0].cycle * 1.05);
    }
    ThroughPlan plan{"Test metro", {}, 3, {90, 200, 330, 420}, {"A", "B", "C", "D"}, 28, 2, 2, 3, 13, 60, 3, 1e9};
    for (double s = 0; s <= 512; s += 1) {
        plan.middle.push_back({s, 50, 0});
    }
    trains_never_meet(make_through_line(fleet, plan, 5), 600);
    // A street with a bend for the tram.
    for (const TramType type : {TramType::old, TramType::single, TramType::modern}) {
        TramPlan tram{"Test tram", 96, type, round_off({{0, 70, 0}, {300, 70, 0}, {300, 70, 300}}, 30).points, 1.8, {{"A", 90, 5}, {"B", 210, 5}, {"C", 420, 5}}};
        const GuidedLine line = make_tram_line(fleet, tram, 5);
        CHECK(line.runs.size() >= 2);
        trains_never_meet(line, line.duties[0].cycle * 1.05);
    }
}

// A railway across a country road: the road closes, the train comes, nobody is hit.
void road_waits_for_the_train() {
    WorldRun run(1);
    const Atlas& atlas = run.life.network().atlas();
    // A straight piece of paved road well inside a region.
    std::optional<RoadPoint> where;
    int rx = 0, rz = 0;
    for (rx = 1; rx < 6 && !where; ++rx) {
        for (rz = 1; rz < 6 && !where; ++rz) {
            for (const auto& road : atlas.roads(rx, rz)) {
                for (std::size_t i = 60; road->kind == RoadKind::paved && !where && i + 60 < road->points.size(); i += 5) {
                    const RoadPoint& p = road->points[i];
                    const double lx = p.x - rx * region_size, lz = p.z - rz * region_size;
                    const RoadPoint &a = road->points[i - 30], &b = road->points[i + 30];
                    if (std::min(lx, lz) > 150 && std::max(lx, lz) < 360 && a.along_x * b.along_x + a.along_z * b.along_z > 0.99 && std::abs(a.height - b.height) < 2 && p.carried == Carried::ground) {
                        where = p;
                    }
                }
            }
        }
    }
    CHECK(where.has_value());
    const Spot at{where->x, where->height + 1, where->z};
    const double ax = -where->along_z, az = where->along_x;  // the rails run across
    auto part = std::make_unique<Transit>(1, false);
    const Transit& transit = *part;
    part->add_line(
        [&](const Fleet& fleet) {
            RailPlan plan = pretend_railway({}, 1, 0, 1);
            plan.middle.clear();
            for (double s = -400; s <= 400; s += 1) {
                plan.middle.push_back({at.x + ax * s, at.y, at.z + az * s});
            }
            return make_railway(fleet, plan, 3);
        },
        {{at, where->along_x, where->along_z, 3.6, 9}});
    run.life.add_part(std::move(part));
    int closings = 0, passes = 0, touches = 0, waited = 0;
    bool closed = false, on_it = false;
    double most_delay = 0;
    for (int i = 0; i < 6000; ++i) {
        run.step({at.x + 20, at.y + 12, at.z + 20});
        const auto& gate = transit.guided()->gates()[0];
        closings += gate.closed && !closed ? 1 : 0;
        closed = gate.closed;
        bool train_here = false;
        for (const Guided::Moving& m : transit.guided()->moving()) {
            most_delay = std::max(most_delay, m.delay);
            for (const Body& car : m.cars) {
                const bool here = flat(car.middle, at) < car.length / 2 + 3;
                train_here = train_here || here;
                for (const Vehicle& v : run.life.traffic().vehicles()) {
                    const Bodies b = run.life.traffic().bodies(v);
                    if (touch(car, b.vehicle) || (b.trailer && touch(car, *b.trailer))) {
                        ++touches;
                    }
                }
            }
        }
        if (train_here) {
            CHECK(gate.closed && gate.shut > 0.99);
        }
        passes += train_here && !on_it ? 1 : 0;
        on_it = train_here;
        if (gate.closed) {
            waited += static_cast<int>(std::ranges::count_if(run.life.traffic().vehicles(), [&](const Vehicle& v) { return v.speed < 0.1 && flat(run.life.traffic().bodies(v).vehicle.middle, at) < 40; }));
        }
    }
    std::println("level crossing: {} trains passed, closed {} times, {} vehicle steps of waiting, trains at most {:.1f} s late", passes, closings, waited, most_delay);
    CHECK(passes >= 2 && closings >= 2 && waited > 0);
    CHECK(touches == 0);
    CHECK(most_delay < 20);
}

int overlaps(const Life& life) {
    std::vector<std::pair<ThingId, Body>> bodies;
    for (const Vehicle& v : life.traffic().vehicles()) {
        const Bodies b = life.traffic().bodies(v);
        bodies.emplace_back(v.id, b.vehicle);
        if (b.trailer) {
            bodies.emplace_back(v.id, *b.trailer);
        }
    }
    int found = 0;
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        for (std::size_t k = i + 1; k < bodies.size(); ++k) {
            found += bodies[i].first != bodies[k].first && touch(bodies[i].second, bodies[k].second) ? 1 : 0;
        }
    }
    return found;
}

void buses_keep_their_timetable() {
    WorldRun run(1);
    const CitySite city = *run.life.network().atlas().city(2, 0);
    const Spot eye{city.x + 64, city.ground + 1.0, city.z + 40};
    std::map<ThingId, double> stood;
    std::vector<double> late;
    long touching = 0, waiting = 0;
    std::size_t most = 0, coaches = 0;
    int off_line = 0;
    std::set<int> numbers;
    constexpr int kSteps = 9000;
    for (int i = 0; i < kSteps; ++i) {
        run.step(eye);
        touching += overlaps(run.life);
        const Transit& t = run.transit();
        most = std::max(most, t.buses().buses().size());
        coaches = std::max(coaches, t.buses().coaches().size());
        waiting += t.stops().people();
        for (const Buses::Bus& bus : t.buses().buses()) {
            const Buses::Line& line = t.buses().lines()[bus.line];
            const Vehicle* v = run.life.traffic().find(bus.id);
            if (v == nullptr) {
                continue;
            }
            numbers.insert(line.number);
            const int on = v->lanes.back();
            off_line += std::ranges::find(line.lanes, on) == line.lanes.end() && std::ranges::find(line.turns, on) == line.turns.end() ? 1 : 0;
            double& before = stood.try_emplace(bus.id, -1).first->second;
            if (before >= 0 && bus.stands < 0) {
                late.push_back(bus.late);
            }
            before = bus.stands;
            if (bus.open) {
                const Buses::Call& call = line.calls[bus.next];
                CHECK(flat(t.stops().place(call.stop).at(0.5, 0), bus.body.at) < 3.2);
            }
        }
    }
    const Transit& t = run.transit();
    CHECK(t.buses().lines().size() >= 4);
    std::ranges::sort(late);
    CHECK(!late.empty());
    std::println("buses: {} lines, up to {} buses and {} coaches near one player, {} departures; half within {:.1f} s of the timetable, nine in ten within {:.1f} s, the worst {:.1f} s", t.buses().lines().size(), most, coaches, late.size(),
                 late[late.size() / 2], late[late.size() * 9 / 10], late.back());
    std::println("    {} got on, {} got off, {:.1f} at the stops on average; {} overlaps", t.stops().boarded(), t.stops().left(), static_cast<double>(waiting) / kSteps, touching);
    for (const Buses::Line& line : t.buses().lines()) {
        std::println("    line {}: {} stops, a round of {:.0f} s, {} buses", line.number, line.calls.size(), line.round, line.buses);
    }
    CHECK(touching == 0 && off_line == 0);
    CHECK(most >= 2 && late.size() >= 20);
    CHECK(late.front() > -0.2);  // never early
    CHECK(late[late.size() * 9 / 10] < 25);
    CHECK(t.stops().boarded() > 10 && t.stops().left() > 10);
}

// Trams down the boulevard of a city, among the cars and through its signals.
void trams_share_the_street() {
    WorldRun run(1);
    const CitySite city = *run.life.network().atlas().city(2, 0);
    auto part = std::make_unique<Transit>(1, false);
    const Transit& transit = *part;
    part->add_line([&](const Fleet& fleet) {
        TramPlan plan{"Tram", 96, TramType::modern, {}, 1.7, {{"North", 100, 10.6}, {"Middle", 226, 10.6}, {"South", 330, 10.6}}};
        for (int s = -215; s <= 215; ++s) {
            plan.middle.push_back({city.x + 0.5, city.ground + 1.0, city.z + 0.5 + s});
        }
        return make_tram_line(fleet, plan, 5);
    });
    run.life.add_part(std::move(part));
    long touching = 0, stood_behind = 0, passed_doors = 0, bells = 0;
    double most_delay = 0, total_delay = 0;
    long samples = 0;
    std::set<ThingId> seen;
    for (int i = 0; i < 9000; ++i) {
        run.step({city.x + 16, city.ground + 1.0, city.z + 30});
        bells += static_cast<long>(transit.guided()->heard().size());
        for (const Guided::Moving& m : transit.guided()->moving()) {
            most_delay = std::max(most_delay, m.delay);
            total_delay += m.delay;
            ++samples;
            const bool open = m.now.moment.stands && m.now.moment.stop >= 0 && m.now.moment.since > 2 && m.now.moment.left > 2;
            for (const Vehicle& v : run.life.traffic().vehicles()) {
                const Bodies b = run.life.traffic().bodies(v);
                for (const Body& car : m.cars) {
                    touching += touch(car, b.vehicle) || (b.trailer && touch(car, *b.trailer)) ? 1 : 0;
                }
                if (open && run.life.traffic().find(v.id) != nullptr) {
                    const double beside = std::abs(b.vehicle.middle.x - m.cars[1].middle.x), along = b.vehicle.middle.z - m.cars[1].middle.z;
                    if (beside < 9 && std::abs(b.vehicle.along_z) > 0.9 && b.vehicle.along_z * (m.cars[0].middle.z - m.cars[1].middle.z) > 0) {
                        const double ahead = along * (m.cars[0].middle.z > m.cars[1].middle.z ? 1 : -1);
                        stood_behind += v.speed < 0.1 && ahead < -12 && ahead > -40 ? 1 : 0;
                        passed_doors += v.speed > 2 && std::abs(ahead) < 6 ? 1 : 0;
                    }
                }
            }
        }
    }
    std::println("trams: {} vehicle steps waiting behind open doors, {} driving past them, {} touching; {:.1f} s late on average, {:.1f} at most; {} strokes of the bell; {} got on, {} off", stood_behind, passed_doors, touching,
                 total_delay / static_cast<double>(std::max(1L, samples)), most_delay, bells, transit.stops().boarded(), transit.stops().left());
    CHECK(samples > 1000 && stood_behind > 0 && bells > 0);
    CHECK(transit.stops().boarded() > 0 && transit.stops().left() > 0);
    CHECK(most_delay < 90);
}

// Gets on, is carried, and is set down at another stop.
void a_player_rides(WorldRun& run, const Transit& transit, const Spot& from, const char* what, double least) {
    double most_apart = 0;
    bool on = false;
    int steps = 0;
    Spot begin{};
    for (; steps < 9000 && !run.server.set_down.contains("rider"); ++steps) {
        if (!on && steps > 20 && steps % 10 == 0) {
            run.wishes.push_back({"rider", 0, false});
        }
        run.step({{"rider", from, 0, 0}});
        const auto rider = transit.riders().riders().find("rider");
        if (!on && rider != transit.riders().riders().end()) {
            on = true;
            begin = rider->second.at;
        }
        if (on && rider != transit.riders().riders().end()) {
            most_apart = std::max(most_apart, flat(rider->second.at, begin));
            CHECK(run.server.seated.contains("rider"));
        }
    }
    CHECK(on);
    CHECK(run.server.set_down.contains("rider"));
    const Spot down = run.server.set_down.at("rider").at;
    double nearest = 1e9;
    for (std::size_t i = 0; i < transit.stops().size(); ++i) {
        const StopPlace& p = transit.stops().place(static_cast<int>(i));
        for (double t = 0; t <= 1; t += 0.05) {
            nearest = std::min(nearest, std::abs(p.at(t, 0).y - down.y) + flat(p.at(t, std::min(0.5, p.depth / 2)), down));
        }
    }
    std::println("riding a {}: {:.0f} blocks away at most, set down after {:.0f} s, {:.2f} from the middle of the stop's strip", what, most_apart, steps * 0.1, nearest);
    CHECK(most_apart > least);
    CHECK(nearest < 0.5);
    run.step({{"rider", down, 0, 0}});
    CHECK(run.life.time() > 0 && transit.riders().riders().empty() && !run.server.seated.contains("rider"));
    std::println("    seat: longest step {:.2f}, most uneven {:.3f}", run.server.longest["seat"], run.server.unevenness["seat"]);
    CHECK(run.server.unevenness["seat"] < 0.35);
    run.server.set_down.clear();
}

void players_ride() {
    {
        WorldRun run(1);
        const CitySite city = *run.life.network().atlas().city(2, 0);
        const metro::BusPlan plan = metro::bus_plan(city);
        a_player_rides(run, run.transit(), {plan.stops[0].x, plan.stops[0].y, plan.stops[0].z}, "bus", 40);
    }
    WorldRun run(1);
    auto part = std::make_unique<Transit>(1, false);
    const Transit& transit = *part;
    const Village village = [&] {
        for (int i = 1;; ++i) {
            if (const auto v = run.life.network().atlas().village(i, 1)) {
                return *v;
            }
        }
    }();
    const Spot start{village.x - 200, 90, village.z};
    part->add_line([&](const Fleet& fleet) { return make_railway(fleet, pretend_railway(start, 1, 0, 420), 3); });
    run.life.add_part(std::move(part));
    a_player_rides(run, transit, {start.x + 43, 92, start.z + 8}, "train", 200);
}

// Looks at the lines of many regions: that aircraft clear the land, ferries keep to deep water, and everything moves
// at speeds its passengers can bear.
void lines_of_the_world_are_sound(std::uint64_t seed) {
    const Atlas atlas(seed);
    const Fleet fleet = make_fleet();
    std::map<std::string, int> counts;
    for (int rx = -4; rx <= 5; ++rx) {
        for (int rz = -4; rz <= 5; ++rz) {
            for (const Found& f : lines_in(atlas, fleet, rx, rz, seed)) {
                const GuidedLine& line = f.line;
                const std::string kind = line.name.substr(0, line.name.find(' '));
                ++counts[kind];
                for (const Run& run : line.runs) {
                    const Duty& duty = line.duties[run.duty];
                    CHECK(duty.cycle > 20 && duty.cycle < 3600);
                    Duty::Now last = duty.at(0);
                    for (double t = 0.5; t < duty.cycle; t += 0.5) {
                        const Duty::Now now = duty.at(t);
                        const Spot a = duty.trips[last.trip].course.guide().at(last.moment.at), b = duty.trips[now.trip].course.guide().at(now.moment.at);
                        const double far = std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
                        if (!line.hidden_ends || now.trip == last.trip) {
                            CHECK(far < 31 * 0.5 || (line.hidden_ends && last.moment.at > now.moment.at));
                        }
                        if (line.kind == LineKind::aircraft && !now.moment.stands) {
                            CHECK(b.y > atlas.ground(b.x, b.z) + 0.5);
                            CHECK(b.y < 310);
                        }
                        if (line.kind == LineKind::ferry && flat(b, line.stops[0].at(0.5, 0)) > 40) {
                            CHECK(atlas.ground(b.x, b.z) < sea_level - 2.9);
                        }
                        last = now;
                    }
                }
                trains_never_meet(line, line.kind == LineKind::train || line.kind == LineKind::metro ? line.duties[0].cycle : 0);
            }
        }
    }
    for (const auto& [kind, count] : counts) {
        std::println("seed {}: {} x {}", seed, count, kind);
    }
    CHECK(counts["Meadow"] > 3 && counts["High"] > 10 && counts["Pier"] > 0);
}

// Watches the balloon and the ferry with a server.
void the_same_seed_gives_the_same_orders() {
    WorldRun a(3), b(3);
    const CitySite city = *a.life.network().atlas().city(2, 2);
    for (int i = 0; i < 600; ++i) {
        a.step({city.x + i * 0.3, city.ground + 1.0, city.z});
        b.step({city.x + i * 0.3, city.ground + 1.0, city.z});
        CHECK(a.server.things == b.server.things);
    }
}

void guided_vehicles_are_shown(std::uint64_t seed) {
    WorldRun run(seed);
    const Atlas atlas(seed);
    const Fleet fleet = make_fleet();
    std::set<std::string> seen;
    for (int rx = -3; rx <= 4; ++rx) {
        for (int rz = -3; rz <= 4; ++rz) {
            for (const Found& f : lines_in(atlas, fleet, rx, rz, stream_seed(seed, "x"))) {
                const std::string kind = f.line.name.substr(0, f.line.name.find(' '));
                if (f.line.stops.empty() || !seen.insert(kind).second) {
                    continue;
                }
                const Spot at = f.line.stops[0].at(0.5, 1);
                std::size_t shown = 0;
                for (int i = 0; i < 4000; ++i) {
                    run.step(at);
                    shown = std::max(shown, run.transit().guided()->all_carriages().size());
                }
                std::println("at {}: {}; {} waited and left", f.line.name, run.life.summary(), run.transit().stops().boarded());
                CHECK(shown > 0);
            }
        }
    }
    for (const auto& [name, step] : run.server.longest) {
        if (name.contains("ferry") || name.contains("balloon") || name.contains("helicopter") || name.contains("airliner") || name.contains("express") || name.contains("metro")) {
            std::println("    {}: longest step {:.2f}, most uneven {:.3f}", name, step, run.server.unevenness[name]);
            CHECK(step < 3.2);
            CHECK(run.server.unevenness[name] < 0.2);
        }
    }
}

}  // namespace

int main() {
    courses_keep_their_limits();
    coaches_follow_the_curve();
    trains_keep_apart();
    road_waits_for_the_train();
    buses_keep_their_timetable();
    trams_share_the_street();
    players_ride();
    lines_of_the_world_are_sound(1);
    guided_vehicles_are_shown(1);
    the_same_seed_gives_the_same_orders();
}
