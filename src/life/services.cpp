#include "life/services.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

#include "life/limits.hpp"
#include "life/places.hpp"

namespace services {

namespace {

constexpr double kInView = 58;           // farther away nobody notices who comes and goes; as in life.cpp
constexpr double kFarFromAll = 118;      // what happens this far from every player may as well stop
constexpr double kApart = 46;            // between two incidents
constexpr double kBigSlot = 75, kSmallSlot = 45;  // seconds; in each there may be something new near a player
constexpr double kBigChance = 0.5, kSmallChance = 0.6;
constexpr int kNeighbourhood = 256;      // blocks; players in the same one share what happens
constexpr int kCellsAtOnce = 160;
constexpr int kCellsOfSurvey = 4096;     // numbers for each survey's questions; the last one asks for the roof
constexpr double kHardLimit = 420;       // seconds that anything may last, whatever happens
constexpr double kLampEvery = 0.35, kLampSwing = 0.5;

struct Label {
    Happening what;
    std::string_view name;
};
constexpr std::array<Label, kHappenings> kNames{{
    {Happening::traffic_stop, "traffic stop"},   {Happening::checkpoint, "checkpoint"},         {Happening::broken_light, "broken light"},     {Happening::chase, "chase"},
    {Happening::fire, "fire"},                   {Happening::bin_fire, "bin fire"},             {Happening::ambulance_call, "ambulance call"}, {Happening::accident, "accident"},
    {Happening::road_works, "road works"},       {Happening::breakdown, "breakdown"},           {Happening::foot_patrol, "foot patrol"},       {Happening::mounted_patrol, "mounted patrol"},
    {Happening::cart_check, "cart check"},       {Happening::speed_check, "speed check"},       {Happening::drive_past, "drive past"},         {Happening::rubbish_round, "rubbish round"},
    {Happening::post_round, "post round"},       {Happening::road_sweeper, "road sweeper"},     {Happening::broom, "broom"},                   {Happening::bus_inspection, "bus inspection"},
    {Happening::window_cleaning, "window cleaning"}, {Happening::gardening, "gardening"},       {Happening::snow_plough, "snow plough"},       {Happening::school_crossing, "school crossing"},
}};

double distance(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

double nearest_of(const std::vector<Viewer>& viewers, const Spot& at) {
    double best = 1e9;
    for (const Viewer& v : viewers) {
        best = std::min(best, distance(v.at, at));
    }
    return best;
}

bool between(double hour, double from, double to) { return from <= to ? hour >= from && hour < to : hour >= from || hour < to; }

// Difference between two directions, from -180 to 180.
double turn_between(double a, double b) { return std::remainder(b - a, 360.0); }

}  // namespace

std::string_view name_of(Happening what) { return std::ranges::find(kNames, what, &Label::what)->name; }

std::optional<Happening> happening_named(std::string_view name) {
    const auto found = std::ranges::find(kNames, name, &Label::name);
    return found == kNames.end() ? std::nullopt : std::optional(found->what);
}

double likelihood(Happening what, Setting setting, Climate climate, double hour) {
    const bool city = setting == Setting::city, country = setting == Setting::country, old = setting == Setting::old_town;
    const bool night = between(hour, 21, 6), working = between(hour, 7, 18);
    switch (what) {
        case Happening::traffic_stop: return city ? 3 : country ? 4 : 0;
        case Happening::checkpoint: return old ? 0 : (city ? 1.2 : 0.8) * (night ? 2.5 : 1);
        case Happening::broken_light: return city ? 1.4 : 0;
        case Happening::chase: return city ? (night ? 1.6 : 0.8) : 0;
        case Happening::fire: return city ? 1.3 : 0;
        case Happening::bin_fire: return city ? 1 : 0;
        case Happening::ambulance_call: return city ? 2.2 : 0;
        case Happening::accident: return city ? 1.8 : country ? 1.6 : 0;
        case Happening::road_works: return old ? 0 : (city ? 2 : 2.4) * (working ? 1 : 0.35);
        case Happening::breakdown: return city ? 1.6 : country ? 3 : 0;
        case Happening::foot_patrol: return city ? 2 : 0;
        case Happening::mounted_patrol: return old ? 3 : 0;
        case Happening::cart_check: return old ? 1.5 : 0;
        case Happening::speed_check: return country ? 1.5 : city ? 0.5 : 0;
        case Happening::drive_past: return city ? 1.4 : country ? 1 : 0;
        case Happening::rubbish_round: return city && between(hour, 5, 12) ? 3 : 0;
        case Happening::post_round: return city && between(hour, 8, 18) ? 2.6 : 0;
        case Happening::road_sweeper: return city && (between(hour, 3, 8) || between(hour, 19, 24)) ? 2.5 : 0;
        case Happening::broom: return city && between(hour, 5, 20) ? 1.8 : 0;
        case Happening::bus_inspection: return city && between(hour, 6, 22) ? 1.2 : 0;
        case Happening::window_cleaning: return city && between(hour, 8, 17) ? 1.6 : 0;
        case Happening::gardening: return city && between(hour, 7, 18) && climate != Climate::cold ? 1.6 : 0;
        case Happening::snow_plough: return climate == Climate::cold && !old ? 4 : 0;
        case Happening::school_crossing: return city && (between(hour, 7.5, 9.5) || between(hour, 14.5, 16.5)) ? 6 : 0;
    }
    return 0;
}

Services::Services(std::uint64_t seed) : seed_(stream_seed(seed, "public services")) {}

double Services::nearest_of_viewers(const ServiceWorld& world, const Spot& at) { return nearest_of(world.viewers, at); }

// ---- One step ----

void Services::step(Scene& scene) {
    clock_ = scene.hour;
    busyness_ = scene.busyness();
    step({
        .time = scene.time,
        .seconds = scene.seconds,
        .viewers = scene.viewers,
        .network = scene.network,
        .walkways = scene.walkways,
        .fleet = scene.fleet,
        .traffic = scene.traffic,
        .orders = scene.orders,
        .lost = [&](ThingId id) { return scene.lost(id); },
        .may_appear = [&](const Spot& at) { return scene.may_appear(at); },
        .is_built = [&](double x, double z) { return scene.is_built(x, z); },
        .setting_at = [&](double x, double z) { return scene.setting_at(x, z); },
        .take_ids = [&](ThingId count) { return scene.take_ids(count); },
        .ask = [&](const GroundQuestion& question, int number) { scene.ask(question, number); },
        .add_vehicle = [&](int lane, double front, int kind) { return scene.add_vehicle(lane, front, scene.fleet.kinds[static_cast<std::size_t>(kind)].name); },
        .drop_vehicle = [&](ThingId id) { scene.drop_vehicle(id); },
        .most_vehicles = scene.limits.all_vehicles + 8,
    });
    // Vehicles stop for whoever stands on the road.
    for (const Incident& i : incidents_) {
        for (const Actor& a : i.actors) {
            if (a.on_road && a.rides_on < 0) {
                scene.obstacle(a.at);
            }
        }
    }
}

void Services::step(const ServiceWorld& world) {
    direct(world);
    for (Incident& i : incidents_) {
        for (Actor& a : i.actors) {
            if (a.gone || world.lost(a.id)) {
                a.gone = true;
            }
        }
        for (Thing& t : i.things) {
            t.gone = t.gone || (t.id != 0 && world.lost(t.id));
        }
        std::erase_if(i.cars, [&](const Car& car) { return world.traffic.find(car.id) == nullptr; });
        if (!i.over) {
            const bool forgotten = nearest_of(world.viewers, i.at) > kFarFromAll;
            if (forgotten || world.time - i.started > kHardLimit) {
                end(world, i, i.success);
                clear_up(world, i, forgotten);
            } else {
                run(world, i);
            }
        }
        if (i.over) {
            clear_up(world, i, nearest_of(world.viewers, i.at) > kFarFromAll);
        }
        move_actors(world, i);
        puff(world, i);
        move_things(world, i);
        if (i.attracts && !i.over) {
            draw_onlookers(world, i);
        }
    }
    std::erase_if(incidents_, [&](const Incident& i) {
        if (!i.over || !i.actors.empty() || !i.things.empty()) {
            return false;
        }
        surveys_.erase(i.survey);
        return true;
    });
    // One survey after another.
    for (auto& [number, s] : surveys_) {
        if (s.asked < s.cells) {
            const int last = std::min(s.cells, s.asked + kCellsAtOnce);
            for (; s.asked < last; ++s.asked) {
                world.ask(s.map.question(s.asked), number * kCellsOfSurvey + s.asked);
            }
            break;
        }
    }
}

void Services::heard(Scene&, int number, const GroundQuestion&, const Ground& ground) {
    const auto found = surveys_.find(number / kCellsOfSurvey);
    if (found == surveys_.end()) {
        return;
    }
    Survey& s = found->second;
    const int cell = number % kCellsOfSurvey;
    if (cell == kCellsOfSurvey - 1) {
        for (Incident& i : incidents_) {
            if (i.survey == s.number) {
                i.height = ground.kind == GroundKind::not_loaded ? -1 : ground.height;
            }
        }
        return;
    }
    s.unloaded = s.unloaded || ground.kind == GroundKind::not_loaded;
    s.map.hear(cell, ground, false);
    s.grounds[static_cast<std::size_t>(cell)] = ground;
    s.grass[static_cast<std::size_t>(cell)] = ground.kind == GroundKind::ground && ground.open_sky && (ground.block == "grass_block" || ground.block == "moss_block");
    if (++s.heard == s.cells) {
        s.map.finish();
        s.finished = true;
    }
}

// ---- The director ----

int Services::big_ones_near(const Spot& at) const {
    constexpr double kNear = 110;
    return static_cast<int>(std::ranges::count_if(incidents_, [&](const Incident& i) { return is_big(i.what) && !i.over && distance(i.at, at) < kNear; }));
}

bool Services::has_room(const ServiceWorld& world, Happening what, const Spot& at) const {
    constexpr double kNear = 110;
    constexpr int kTroupe = 7;  // people that one play may need
    int same = 0, all = 0, cars = 0;
    for (const Incident& i : incidents_) {
        cars += static_cast<int>(i.cars.size());
        if (!i.over && distance(i.at, at) < kNear) {
            same += is_big(i.what) == is_big(what) ? 1 : 0;
            all += i.what == what ? 1 : 0;
        }
    }
    const auto share = [&](int limit) { return static_cast<int>(limit * busyness_); };
    return same < (is_big(what) ? limits_.big_near : std::max(1, share(limits_.small_near))) && all == 0 && people() + kTroupe <= share(limits_.all_people) &&
           people_near(at, kNear) + kTroupe <= share(limits_.people) && things() + 20 <= share(limits_.all_things) && cars + 2 <= limits_.all_vehicles &&
           static_cast<int>(world.traffic.vehicles().size()) + 2 <= world.most_vehicles;
}

void Services::direct(const ServiceWorld& world) {
    if (!requests_.empty() && world.time >= request_again_) {
        request_again_ = world.time + 1;
        const Happening what = requests_.front();
        for (const Viewer& viewer : world.viewers) {
            if (try_to_start(world, what, viewer, Rng(hash_at(seed_, static_cast<int>(world.time * 10), static_cast<int>(what), 77)))) {
                requests_.erase(requests_.begin());
                break;
            }
        }
    }
    if (!directs_) {
        return;
    }
    for (const Viewer& viewer : world.viewers) {
        const int cx = static_cast<int>(std::floor(viewer.at.x / kNeighbourhood)), cz = static_cast<int>(std::floor(viewer.at.z / kNeighbourhood));
        for (const bool big : {true, false}) {
            const double length = big ? kBigSlot : kSmallSlot;
            const long slot = static_cast<long>(std::floor(world.time / length));
            const std::uint64_t dice = hash_at(stream_seed(seed_, big ? "big" : "small"), cx, static_cast<int>(slot), cz);
            Rng rng(dice);
            const bool something = rng.chance((big ? kBigChance : kSmallChance));
            const double when = (static_cast<double>(slot) + rng.range(0.05, 0.6)) * length;
            // A few tries, as the first choice may not have a place here.
            constexpr int kTries = 8;
            const int attempt = static_cast<int>(std::floor((world.time - when) / 1.5));
            if (!something || attempt < 0 || attempt >= kTries) {
                continue;
            }
            // Which slot of which neighbourhood; the last bit tells big from small.
            const std::pair<long, int> key{slot * 2 + (big ? 1 : 0), static_cast<int>(hash_at(1, cx, 0, cz) & 0x3fffffffU)};
            const double tried = std::fmod(world.time - when, 1.5);
            if (planned_.contains(key) || tried >= world.seconds) {
                continue;
            }
            for (int skipped = 0; skipped < attempt; ++skipped) {
                rng.bits();
            }
            const Setting setting = world.setting_at(viewer.at.x, viewer.at.z);
            const Climate climate = world.network.atlas().climate(viewer.at.x, viewer.at.z);
            double total = 0;
            std::array<double, kHappenings> chances{};
            for (int k = 0; k < kHappenings; ++k) {
                const auto what = static_cast<Happening>(k);
                chances[static_cast<std::size_t>(k)] = is_big(what) == big ? likelihood(what, setting, climate, clock_) : 0;
                total += chances[static_cast<std::size_t>(k)];
            }
            double pick = rng.unit() * total;
            for (int k = 0; k < kHappenings && total > 0; ++k) {
                pick -= chances[static_cast<std::size_t>(k)];
                if (pick < 0) {
                    if (try_to_start(world, static_cast<Happening>(k), viewer, rng)) {
                        planned_.insert(key);
                    }
                    break;
                }
            }
        }
    }
    // What is long past needs no remembering.
    while (planned_.size() > 200) {
        planned_.erase(planned_.begin());
    }
}

bool Services::try_to_start(const ServiceWorld& world, Happening what, const Viewer& viewer, Rng rng) {
    if (!has_room(world, what, viewer.at)) {
        return false;
    }
    Incident i;
    i.number = next_number_;
    i.what = what;
    i.rng = rng;
    i.started = i.since = world.time;
    if (!find_place(world, i, viewer)) {
        return false;
    }
    ++next_number_;
    i.setting = world.setting_at(i.at.x, i.at.z);
    history_.push_back({what, world.time, 0, i.at, false});
    i.count = 0;
    incidents_.push_back(std::move(i));
    return true;
}

// A stretch of lane with room before and behind, where one can see it but does not stand on it.
bool Services::find_halt(const ServiceWorld& world, Incident& i, const Viewer& viewer, std::uint16_t ways, double before, double after, double nearest, double farthest) {
    std::vector<std::pair<int, double>> choices;
    const RegionKey low = region_of(viewer.at.x - farthest, viewer.at.z - farthest), high = region_of(viewer.at.x + farthest, viewer.at.z + farthest);
    for (int rx = low.first; rx <= high.first; ++rx) {
        for (int rz = low.second; rz <= high.second; ++rz) {
            int last = -1;
            for (const Stretch& s : world.network.stretches({rx, rz})) {
                const Lane& lane = world.network.lanes()[static_cast<std::size_t>(s.lane)];
                const bool wide = lane.way == Way::freeway || lane.way == Way::boulevard;
                if ((ways & only(lane.way)) == 0 || (wide && lane.number == 0) || lane.end - lane.begin < before + after) {
                    continue;
                }
                // One place on each short lane, several on a long one.
                const bool is_short = lane.end - lane.begin < 80;
                if (is_short && s.lane == last) {
                    continue;
                }
                last = s.lane;
                const double at = is_short ? lerp(lane.begin + before, lane.end - after, i.rng.unit()) : (s.from + s.to) / 2;
                const Spot spot = lane.path.at(at).at;
                const double away = distance(spot, viewer.at);
                if (at < lane.begin + before || at > lane.end - after || away < nearest || away > farthest || !world.is_built(spot.x, spot.z)) {
                    continue;
                }
                const bool taken = std::ranges::any_of(incidents_, [&](const Incident& other) { return distance(other.at, spot) < kApart; });
                if (!taken && !(world.setting_at(spot.x, spot.z) == Setting::country && world.network.near_bridge(spot.x, spot.z))) {
                    choices.emplace_back(s.lane, at);
                }
            }
        }
    }
    if (choices.empty()) {
        return false;
    }
    const auto& [lane, at] = choices[static_cast<std::size_t>(i.rng.bits() % choices.size())];
    i.lane = lane;
    i.stop = at;
    i.at = world.network.lanes()[static_cast<std::size_t>(lane)].path.at(at).at;
    return true;
}

bool Services::find_beat(const ServiceWorld& world, const Viewer& viewer, Beat& beat, Rng& rng) const {
    std::vector<const Stretch*> choices;
    constexpr double kFarthest = 62;
    const RegionKey low = region_of(viewer.at.x - kFarthest, viewer.at.z - kFarthest), high = region_of(viewer.at.x + kFarthest, viewer.at.z + kFarthest);
    for (int rx = low.first; rx <= high.first; ++rx) {
        for (int rz = low.second; rz <= high.second; ++rz) {
            for (const Stretch& s : world.walkways.stretches({rx, rz})) {
                const double away = distance(s.middle, viewer.at);
                if (away > 14 && away < kFarthest && world.is_built(s.middle.x, s.middle.z) && world.may_appear(s.middle) &&
                    world.walkways.all()[static_cast<std::size_t>(s.lane)].setting == Setting::city) {
                    choices.push_back(&s);
                }
            }
        }
    }
    if (choices.empty()) {
        return false;
    }
    const Stretch& s = *choices[static_cast<std::size_t>(rng.bits() % choices.size())];
    beat.way = s.lane;
    beat.along = (s.from + s.to) / 2;
    const Path& path = world.walkways.all()[static_cast<std::size_t>(s.lane)].path;
    // Towards the player.
    beat.direction = distance(path.points.front(), viewer.at) < distance(path.points.back(), viewer.at) ? -1 : 1;
    return true;
}

// ---- What plays are made of ----

void Services::next(const ServiceWorld& world, Incident& i) const {
    ++i.stage;
    i.since = world.time;
}

void Services::end(const ServiceWorld& world, Incident& i, bool success) {
    if (i.over) {
        return;
    }
    i.over = true;
    i.success = success;
    i.since = world.time;
    i.smoke.reset();
    for (Report& report : history_) {
        if (report.what == i.what && report.started == i.started && report.ended == 0) {
            report.ended = world.time;
            report.success = success;
            break;
        }
    }
}

// Sends everybody and everything away; what is seen goes a little later.
void Services::clear_up(const ServiceWorld& world, Incident& i, bool at_once) {
    for (const int closure : i.closures) {
        world.traffic.open_lane(closure);
    }
    i.closures.clear();
    for (const int gate : i.gates) {
        world.traffic.remove_gate(gate);
    }
    i.gates.clear();
    while (!i.cars.empty()) {
        dismiss(world, i, i.cars.back().id);
    }
    for (Thing& t : i.things) {
        const bool stays = t.rises > 0 || (t.with != 0 && std::ranges::any_of(i.actors, [&](const Actor& a) { return a.id == t.with && !a.gone; }));
        t.gone = t.gone || at_once || !stays;
    }
    for (Actor& a : i.actors) {
        if (at_once) {
            a.gone = true;
        } else {
            leave(world, a);
        }
    }
}

double Services::heading(const ServiceWorld& world, const Incident& i) const {
    const Pose pose = world.network.lanes()[static_cast<std::size_t>(i.lane)].path.at(i.stop);
    return yaw_of(pose.along_x, pose.along_z);
}

Spot Services::place_by(const ServiceWorld& world, const Incident& i, double ahead, double right) const {
    const Pose pose = world.network.lanes()[static_cast<std::size_t>(i.lane)].path.at(i.stop + ahead);
    Spot out{pose.at.x - pose.along_z * right * kKerbSide, pose.at.y, pose.at.z + pose.along_x * right * kKerbSide};
    if (const auto s = surveys_.find(i.survey); s != surveys_.end() && s->second.finished) {
        if (const int cell = s->second.map.cell_at(out); cell >= 0) {
            const Ground& g = s->second.grounds[static_cast<std::size_t>(cell)];
            if (g.kind == GroundKind::ground && std::abs(g.height - pose.at.y) < 1.6) {
                out.y = g.height;
            }
        }
    }
    return out;
}

void Services::survey(Incident& i, const Spot& middle, int size) {
    surveys_.erase(i.survey);
    i.survey = next_number_++;
    const Commons map(static_cast<int>(std::floor(middle.x)) - size / 2, static_cast<int>(std::floor(middle.z)) - size / 2, size, size, static_cast<int>(std::lround(middle.y)));
    Survey s{i.survey, map, size * size, 0, 0, false, false, {}, {}};
    s.grass.assign(static_cast<std::size_t>(s.cells), 0);
    s.grounds.assign(static_cast<std::size_t>(s.cells), {});
    surveys_.emplace(i.survey, std::move(s));
}

Services::Survey* Services::survey_of(const Incident& i) {
    const auto found = surveys_.find(i.survey);
    return found == surveys_.end() ? nullptr : &found->second;
}

bool Services::surveyed(const ServiceWorld& world, Incident& i) {
    const Survey* s = survey_of(i);
    if (s == nullptr || (s->finished && (s->unloaded || s->map.open().size() < 30)) || in_stage(world, i) > 25) {
        end(world, i, false);
        return false;
    }
    return s->finished;
}

// People go round the vehicles, not through them.
void Services::keep_clear_of_cars(const ServiceWorld& world, Incident& i) {
    Survey* s = survey_of(i);
    if (s == nullptr || !s->finished) {
        return;
    }
    for (const Car& car : i.cars) {
        const Vehicle* v = world.traffic.find(car.id);
        if (v == nullptr || !v->standing) {
            continue;
        }
        const Body body = world.traffic.bodies(*v).vehicle;
        for (int cell = 0; cell < s->cells; ++cell) {
            const Spot at = s->map.place(cell);
            if (distance(at, body.middle) < 7 && touch(body, {{at.x, body.middle.y, at.z}, 0, 1, 0, 0.5, 0.5})) {
                s->map.hear(cell, Ground{}, false);
            }
        }
    }
    s->map.finish();
}

std::optional<Spot> Services::free_spot(const Incident& i, const Spot& wish, double reach) {
    const Survey* s = survey_of(i);
    if (s == nullptr || !s->finished) {
        return std::nullopt;
    }
    std::pair<double, int> best{reach, -1};
    for (const int cell : s->map.open()) {
        best = std::min(best, {distance(s->map.place(cell), wish), cell});
    }
    return best.second < 0 ? std::nullopt : std::optional(s->map.place(best.second));
}

double Services::open_to(const ServiceWorld& world, const Incident& i, double ahead, double from, double to) {
    const Survey* s = survey_of(i);
    if (s == nullptr || !s->finished) {
        return from;
    }
    double height = place_by(world, i, ahead, from).y;
    for (double right = from; right <= to; right += 0.5) {
        const Spot at = place_by(world, i, ahead, right);
        const int cell = s->map.cell_at(at);
        const Ground* g = cell < 0 ? nullptr : &s->grounds[static_cast<std::size_t>(cell)];
        if (g == nullptr || g->kind != GroundKind::ground || std::abs(g->height - height) > 0.6 || !suits(Moves::walks, true, *g)) {
            return right - 0.5;
        }
        height = g->height;
    }
    return to;
}

// ---- Vehicles ----

bool Services::is_wide(const ServiceWorld& world, const Incident& i) const {
    const Way way = world.network.lanes()[static_cast<std::size_t>(i.lane)].way;
    return way == Way::boulevard || way == Way::freeway;
}

double Services::kerb(const ServiceWorld& world, const Incident& i) const { return world.traffic.room_beside(i.lane, 0); }

double Services::shoulder(const ServiceWorld& world, const Incident& i, int kind) const {
    return world.traffic.room_beside(i.lane, world.fleet.kinds[static_cast<std::size_t>(kind)].width);
}

double Services::pass_for(const ServiceWorld&, const Incident&, double width, double aside) const {
    constexpr double kWidest = 2.54, kBetween = 0.3;
    return aside - width / 2 - kBetween - kWidest / 2;
}

bool Services::close(const ServiceWorld& world, Incident& i, double behind, double ahead, double pass) {
    std::vector<ThingId> own;
    for (const Car& car : i.cars) {
        own.push_back(car.id);
    }
    const auto id = world.traffic.close_lane(i.lane, i.stop - behind, i.stop + ahead, pass, own);
    if (id) {
        i.closures.push_back(*id);
    }
    return id.has_value();
}

bool Services::is_closed(const ServiceWorld& world, const Incident& i) const {
    return std::ranges::all_of(i.closures, [&](int id) { return world.traffic.is_shut(id); });
}

void Services::reopen(const ServiceWorld& world, Incident& i) {
    for (const int id : i.closures) {
        world.traffic.open_lane(id);
    }
    i.closures.clear();
}

ThingId Services::call(const ServiceWorld& world, Incident& i, int kind, const Halt& halt, double least_drive, double pace, std::optional<Place> origin) {
    if (static_cast<int>(world.traffic.vehicles().size()) >= world.most_vehicles || world.time < i.call_again) {
        return 0;
    }
    i.call_again = world.time + 0.6;
    const auto far = world.traffic.ways_to(halt.lane, halt.at, kind);
    const VehicleKind& k = world.fleet.kinds[static_cast<std::size_t>(kind)];
    const Spot goal = world.network.lanes()[static_cast<std::size_t>(halt.lane)].path.at(halt.at).at;
    constexpr double kFarthest = 150, kLongestDrive = 260;
    std::vector<std::pair<int, double>> choices;
    const RegionKey low = region_of(goal.x - kFarthest, goal.z - kFarthest), high = region_of(goal.x + kFarthest, goal.z + kFarthest);
    for (int rx = low.first; rx <= high.first; ++rx) {
        for (int rz = low.second; rz <= high.second; ++rz) {
            for (const Stretch& s : world.network.stretches({rx, rz})) {
                const auto rest = far.find(s.lane);
                const Lane& lane = world.network.lanes()[static_cast<std::size_t>(s.lane)];
                if (rest == far.end() || !k.uses(lane.way) || !world.is_built(s.middle.x, s.middle.z)) {
                    continue;
                }
                const double from = s.from + i.rng.range(0, s.to - s.from), drive = rest->second - (from - lane.begin);
                const double away = nearest_of(world.viewers, s.middle);
                if (drive >= least_drive && drive < kLongestDrive && away > 30 && away < 135 && world.may_appear(lane.path.at(from).at)) {
                    choices.emplace_back(s.lane, from);
                }
            }
        }
    }
    // From where its station is, if that is known and one of the ways here begins there.
    const std::optional<Address> home = origin ? addresses_.nearest(world.network, *origin, goal) : std::nullopt;
    const auto from_home = [&](const std::pair<int, double>& c) { return distance(world.network.lanes()[static_cast<std::size_t>(c.first)].path.at(c.second).at, home->at) - home->reach; };
    constexpr int kTries = 10;
    for (int n = 0; n < kTries && !choices.empty(); ++n) {
        std::size_t pick = static_cast<std::size_t>(i.rng.bits() % choices.size());
        if (home && n < kTries / 2) {
            pick = static_cast<std::size_t>(std::ranges::min_element(choices, {}, from_home) - choices.begin());
        }
        const auto [lane, from] = choices[pick];
        choices.erase(choices.begin() + static_cast<std::ptrdiff_t>(pick));
        const std::optional<ThingId> added = world.add_vehicle(lane, from, kind);
        if (!added) {
            continue;
        }
        const ThingId id = *added;
        if (!world.traffic.send(id, halt)) {
            world.drop_vehicle(id);
            continue;
        }
        world.traffic.hurry(id, false, pace);
        i.cars.push_back({id, kind});
        i.call_again = 0;
        return id;
    }
    return 0;
}

void Services::send_home(const ServiceWorld& world, ThingId car, Place place, const Spot& near) {
    if (const auto home = addresses_.nearest(world.network, place, near)) {
        world.traffic.send_to(car, home->at);
    }
}

void Services::dismiss(const ServiceWorld& world, Incident& i, ThingId car) {
    lights_off(i, car);
    for (Thing& t : i.things) {
        t.gone = t.gone || (t.on_vehicle == car && i.over);
    }
    world.traffic.hurry(car, false, 1);
    world.traffic.let_go(car);
    std::erase_if(i.cars, [&](const Car& c) { return c.id == car; });
}

bool Services::stands(const ServiceWorld& world, ThingId car) const {
    const Vehicle* v = world.traffic.find(car);
    return v != nullptr && v->standing;
}

bool Services::has_come(const ServiceWorld& world, Incident& i, ThingId car, double patience) {
    if (world.traffic.find(car) == nullptr || in_stage(world, i) > patience) {
        end(world, i, false);
        return false;
    }
    return stands(world, car);
}

void Services::light_up(const ServiceWorld& world, Incident& i, ThingId car, bool amber) {
    const Vehicle* v = world.traffic.find(car);
    if (v == nullptr || std::ranges::any_of(i.things, [&](const Thing& t) { return t.lamp && t.on_vehicle == car && !t.gone; })) {
        return;
    }
    const VehicleKind& k = world.fleet.kinds[static_cast<std::size_t>(v->kind)];
    // On the roof of the cab; a car has it in the middle.
    const double ahead = k.length < 4.6 ? -0.37 : k.length < 5.6 ? 1.07 : k.length / 2 - 0.95;
    const int number = fix_to(world, i, amber ? own_.props.amber_light : own_.props.blue_light, car, {0, k.height, ahead});
    thing(i, number)->lamp = true;
}

void Services::lights_off(Incident& i, ThingId car) {
    for (Thing& t : i.things) {
        t.gone = t.gone || (t.lamp && t.on_vehicle == car);
    }
}

// Beside a vehicle, so many blocks behind its front.
Spot Services::door(const ServiceWorld& world, ThingId car, bool right, double back) const {
    const Vehicle* v = world.traffic.find(car);
    if (v == nullptr) {
        return {};
    }
    const Body b = world.traffic.bodies(*v).vehicle;
    const double ahead = b.length / 2 - back, side = (b.width / 2 + 0.45) * (right ? kKerbSide : -kKerbSide);
    return {b.middle.x + b.along_x * ahead - b.along_z * side, b.middle.y, b.middle.z + b.along_z * ahead + b.along_x * side};
}

// ---- People ----

Services::Actor& Services::bring(const ServiceWorld& world, Incident& i, int role, Being who, const Spot& at, double yaw) {
    Actor a;
    a.id = world.take_ids(1);
    a.role = role;
    a.who = std::move(who);
    a.at = at;
    a.yaw = yaw;
    a.pace = i.rng.range(1.35, 1.65);
    a.turned = world.time;
    world.orders.mobs.push_back({a.id, a.who.type, Mind::none, a.who.options, at, static_cast<float>(yaw)});
    i.actors.push_back(std::move(a));
    return i.actors.back();
}

Services::Actor& Services::let_out(const ServiceWorld& world, Incident& i, int role, Being who, ThingId car, double back) {
    const Spot at = door(world, car, true, back);
    const Vehicle* v = world.traffic.find(car);
    const Body b = v == nullptr ? Body{} : world.traffic.bodies(*v).vehicle;
    Spot stands = at;
    if (const auto free = free_spot(i, at, 1.6)) {
        stands.y = free->y;
    }
    return bring(world, i, role, std::move(who), stands, yaw_of(-b.along_z * kKerbSide, b.along_x * kKerbSide));
}

Services::Actor* Services::actor(Incident& i, int role) const {
    const auto found = std::ranges::find_if(i.actors, [&](const Actor& a) { return a.role == role && !a.gone; });
    return found == i.actors.end() ? nullptr : &*found;
}

void Services::go(Incident& i, Actor& a, const Spot& to, std::optional<double> faces) {
    a.faces = faces;
    a.busy = false;
    a.along = 0;
    a.way = {};
    a.boards = 0;
    a.beat.reset();
    a.follows = 0;
    if (distance(a.at, to) < 0.15) {
        return;
    }
    const Survey* s = survey_of(i);
    if (s != nullptr && s->finished) {
        const auto from = free_spot(i, a.at, 3), goal = free_spot(i, to, 3);
        if (from && goal) {
            const int first = s->map.cell_at(*from), last = s->map.cell_at(*goal);
            const auto found = first == last ? std::nullopt : s->map.way(first, last);
            a.way.add(a.at);
            if (found) {
                for (const Spot& p : found->points) {
                    a.way.add(p);
                }
            } else {
                a.way.add(*goal);
            }
            // The exact place, if that is only a step within the last cell.
            if (distance(*goal, to) < 0.75) {
                a.way.add({to.x, goal->y, to.z});
            }
        }
    }
    if (a.way.points.size() < 2) {
        a.way = {};
        constexpr double kFewSteps = 5;
        if (distance(a.at, to) < kFewSteps) {
            a.way.add(a.at);
            a.way.add(to);
        }
    }
    if (a.way.points.size() < 2) {
        a.way = {};
    }
}

void Services::board(const ServiceWorld& world, Incident& i, Actor& a, ThingId car, double back) {
    go(i, a, door(world, car, true, back));
    a.boards = car;
    if (!walks(a)) {
        a.gone = distance(a.at, door(world, car, true, back)) < 3;
        if (!a.gone) {
            leave(world, a);
        }
    }
}

void Services::board_all(const ServiceWorld& world, Incident& i, ThingId car, double back) {
    for (Actor& a : i.actors) {
        if (a.boards == 0 && !a.leaves) {
            board(world, i, a, car, back);
        }
    }
}

void Services::leave(const ServiceWorld& world, Actor& a) const {
    if (!a.leaves) {
        a.leaves = true;
        a.leaves_since = world.time;
    }
}

int Services::still_out(const Incident& i) const {
    return static_cast<int>(std::ranges::count_if(i.actors, [](const Actor& a) { return !a.gone && a.boards != 0; }));
}

// On along the pavement; at a corner round it, never across the road.
void Services::step_beat(const ServiceWorld& world, Actor& a) {
    Beat& b = *a.beat;
    if (a.pause > 0) {
        a.pause -= world.seconds;
        return;
    }
    const Walkway* way = &world.walkways.all()[static_cast<std::size_t>(b.way)];
    b.along += b.direction * a.pace * world.seconds;
    if (b.along < 0 || b.along > way->path.length()) {
        const auto& links = b.along < 0 ? way->from_start : way->from_end;
        const auto on = std::ranges::find_if(links, [&](const Walkway::Link& link) { return world.walkways.all()[static_cast<std::size_t>(link.walkway)].junction < 0; });
        ++b.blocks;
        if (on == links.end()) {
            b.along = std::clamp(b.along, 0.0, way->path.length());
            b.direction = -b.direction;
        } else {
            b.way = on->walkway;
            b.along = on->at;
            way = &world.walkways.all()[static_cast<std::size_t>(b.way)];
            b.direction = b.along < 1 ? 1 : -1;
        }
    }
    Pose pose = way->path.at(b.along);
    pose.along_x *= b.direction;
    pose.along_z *= b.direction;
    const double most = a.pace * 1.6 * world.seconds;
    Spot goal{pose.at.x - pose.along_z * b.aside, pose.at.y, pose.at.z + pose.along_x * b.aside};
    if (const double away = distance(goal, a.at); away > most) {
        goal = {lerp(a.at.x, goal.x, most / away), goal.y, lerp(a.at.z, goal.z, most / away)};
    }
    if (distance(goal, a.at) > 1e-3) {
        a.yaw = yaw_to(a.at, goal);
    }
    a.at = goal;
}

void Services::move_actors(const ServiceWorld& world, Incident& i) {
    for (Actor& a : i.actors) {
        if (a.gone) {
            continue;
        }
        const Spot before = a.at;
        const double yaw_before = a.yaw;
        if (a.leaves) {
            constexpr double kLongestLeave = 40;
            if (world.may_appear(a.at) || nearest_of(world.viewers, a.at) > kInView || world.time - a.leaves_since > kLongestLeave) {
                a.gone = true;
                continue;
            }
        }
        if (a.beat) {
            step_beat(world, a);
        } else if (a.follows != 0) {
            const auto leader = std::ranges::find(i.actors, a.follows, &Actor::id);
            if (leader == i.actors.end() || leader->gone) {
                a.follows = 0;
                a.boards == 0 ? leave(world, a) : static_cast<void>(a.gone = true);
            } else if (!leader->trail.empty()) {
                double behind = distance(leader->at, leader->trail.back().at);
                std::size_t n = leader->trail.size() - 1;
                while (n > 0 && behind < a.distance) {
                    behind += distance(leader->trail[n].at, leader->trail[n - 1].at);
                    --n;
                }
                const Pose& p = leader->trail[n];
                const double most = 2.2 * world.seconds, away = distance(p.at, a.at);
                if (behind >= a.distance && away > 0.02) {
                    a.yaw = yaw_to(a.at, p.at);
                    const double t = std::min(1.0, most / away);
                    a.at = {lerp(a.at.x, p.at.x, t), p.at.y, lerp(a.at.z, p.at.z, t)};
                }
            }
        } else if (a.rides_on >= 0) {
            if (const Thing* t = thing(i, a.rides_on)) {
                const double turn = t->yaw * std::numbers::pi / 180, along_x = -std::sin(turn), along_z = std::cos(turn);
                a.at = {t->at.x + along_x * a.ahead + along_z * a.left, t->at.y, t->at.z + along_z * a.ahead - along_x * a.left};
            }
        } else if (walks(a)) {
            if (a.pause > 0) {
                a.pause -= world.seconds;
            } else {
                a.along += a.pace * world.seconds;
                const Pose pose = a.way.at(std::min(a.along, a.way.length()));
                a.at = pose.at;
                a.yaw = yaw_of(pose.along_x, pose.along_z);
                if (a.along >= a.way.length()) {
                    a.way = {};
                    a.yaw = a.faces.value_or(a.yaw);
                    a.gone = a.boards != 0;
                }
            }
        }
        if (a.gone) {
            continue;
        }
        if (a.busy && !walks(a) && world.time - a.turned > 0.7) {
            // Arms cannot be moved one by one, so work shows as turning to and fro.
            a.turned = world.time + i.rng.range(0, 0.6);
            a.yaw = a.faces.value_or(a.yaw) + i.rng.range(-24, 24);
        }
        const bool moved = distance(a.at, before) > 0.004 || std::abs(a.at.y - before.y) > 0.004;
        if (moved || std::abs(turn_between(yaw_before, a.yaw)) > 1) {
            world.orders.steps.push_back({a.id, a.at, static_cast<float>(std::remainder(a.yaw, 360.0)), 0});
        }
        if (moved) {
            const double turn = a.yaw * std::numbers::pi / 180;
            a.trail.push_back({a.at, -std::sin(turn), std::cos(turn)});
            if (a.trail.size() > 80) {
                a.trail.erase(a.trail.begin(), a.trail.begin() + 40);
            }
        }
    }
    for (const Actor& a : i.actors) {
        if (a.gone) {
            // It may have been given life, or a step, only a moment ago.
            std::erase_if(world.orders.steps, [&](const Step& s) { return s.id == a.id; });
            if (std::erase_if(world.orders.mobs, [&](const SpawnMob& m) { return m.id == a.id; }) == 0) {
                world.orders.remove.push_back(a.id);
            }
        }
    }
    std::erase_if(i.actors, [](const Actor& a) { return a.gone; });
}

// ---- Things ----

int Services::put(const ServiceWorld& world, Incident& i, std::uint16_t model, const Spot& at, double yaw, double pitch, bool on_road) {
    Thing t;
    t.number = next_number_++;
    t.model = model;
    t.at = at;
    t.yaw = yaw;
    t.pitch = pitch;
    t.on_road = on_road;
    t.born = world.time;
    i.things.push_back(t);
    return t.number;
}

int Services::fix_to(const ServiceWorld& world, Incident& i, std::uint16_t model, ThingId car, const Spot& offset, double turn) {
    const int number = put(world, i, model, {}, 0);
    Thing& t = i.things.back();
    t.on_vehicle = car;
    t.offset = offset;
    t.turn = turn;
    return number;
}

int Services::give(const ServiceWorld& world, Incident& i, std::uint16_t model, ThingId who, const Spot& offset, double turn, ThingId second) {
    const int number = put(world, i, model, {}, 0);
    Thing& t = i.things.back();
    t.with = who;
    t.and_with = second;
    t.offset = offset;
    t.turn = turn;
    return number;
}

Services::Thing* Services::thing(Incident& i, int number) {
    const auto found = std::ranges::find_if(i.things, [&](const Thing& t) { return t.number == number && !t.gone; });
    return found == i.things.end() ? nullptr : &*found;
}

void Services::take_away(Incident& i, int number) {
    if (Thing* t = thing(i, number)) {
        t->gone = true;
    }
}

void Services::puff(const ServiceWorld& world, Incident& i) {
    if (!i.smoke || i.smoke->strength <= 0) {
        return;
    }
    i.smoke->due += i.smoke->strength * world.seconds;
    if (i.smoke->due < 1) {
        return;
    }
    i.smoke->due -= 1;
    if (things() >= static_cast<int>(limits_.all_things * busyness_)) {
        return;
    }
    const double off = i.smoke->small ? 0.12 : 0.6;
    put(world, i, own_.props.smoke[0], {i.smoke->at.x + i.rng.range(-off, off), i.smoke->at.y, i.smoke->at.z + i.rng.range(-off, off)}, i.rng.range(-180, 180));
    Thing& t = i.things.back();
    t.rises = i.smoke->small ? 0.9 : 1.35;
    // The wind blows the same way for everyone.
    const double wind = static_cast<double>(seed_ % 360) * std::numbers::pi / 180;
    t.drifts = {std::cos(wind) * 0.35, 0, std::sin(wind) * 0.35};
}

void Services::move_things(const ServiceWorld& world, Incident& i) {
    for (Thing& t : i.things) {
        if (t.gone) {
            continue;
        }
        if (t.on_vehicle != 0) {
            const Vehicle* v = world.traffic.find(t.on_vehicle);
            if (v == nullptr) {
                t.gone = true;
                continue;
            }
            const Body b = world.traffic.bodies(*v).vehicle;
            const double swing = t.lamp ? (static_cast<long>(world.time / kLampEvery) % 2 == 0 ? kLampSwing : -kLampSwing) : 0;
            const double left = t.offset.x + swing, climb = -std::tan(b.pitch * std::numbers::pi / 180);
            t.at = {b.middle.x + b.along_x * t.offset.z + b.along_z * left, b.middle.y + t.offset.y + climb * t.offset.z, b.middle.z + b.along_z * t.offset.z - b.along_x * left};
            t.yaw = yaw_of(b.along_x, b.along_z) + t.turn;
        } else if (t.with != 0) {
            const auto who = std::ranges::find(i.actors, t.with, &Actor::id);
            const auto second = std::ranges::find(i.actors, t.and_with, &Actor::id);
            if (who == i.actors.end()) {
                t.gone = true;
                continue;
            }
            double yaw = who->yaw;
            Spot at = who->at;
            if (t.and_with != 0 && second != i.actors.end()) {
                at = {(who->at.x + second->at.x) / 2, who->at.y, (who->at.z + second->at.z) / 2};
                yaw = distance(who->at, second->at) > 0.3 ? yaw_to(second->at, who->at) : yaw;
            }
            const double turn = yaw * std::numbers::pi / 180, along_x = -std::sin(turn), along_z = std::cos(turn);
            t.at = {at.x + along_x * t.offset.z + along_z * t.offset.x, at.y + t.offset.y, at.z + along_z * t.offset.z - along_x * t.offset.x};
            t.yaw = yaw + t.turn;
        } else if (t.rises > 0) {
            t.at.x += t.drifts.x * world.seconds;
            t.at.y += t.rises * world.seconds;
            t.at.z += t.drifts.z * world.seconds;
            // A cloud grows and gets paler as it rises, then it is gone.
            constexpr double kAge = 2.6;
            const int age = static_cast<int>((world.time - t.born) / kAge);
            if (age > 2) {
                t.gone = true;
                continue;
            }
            if (age != t.age && t.id != 0) {
                world.orders.remove.push_back(t.id);
                t.id = 0;
                t.age = age;
                t.model = own_.props.smoke[static_cast<std::size_t>(age)];
            }
        }
        const auto yaw = static_cast<float>(std::remainder(t.yaw, 360.0)), pitch = static_cast<float>(t.pitch);
        if (t.id == 0) {
            t.id = world.take_ids(1);
            world.orders.models.push_back({t.id, t.model, t.at, yaw, pitch});
        } else if (distance(t.at, t.sent) > 0.004 || std::abs(t.at.y - t.sent.y) > 0.004 || std::abs(turn_between(t.yaw, t.sent_yaw)) > 0.5 || std::abs(t.pitch - t.sent_pitch) > 0.2) {
            world.orders.steps.push_back({t.id, t.at, yaw, pitch});
        } else {
            continue;
        }
        t.sent = t.at;
        t.sent_yaw = t.yaw;
        t.sent_pitch = t.pitch;
    }
    for (const Thing& t : i.things) {
        if (t.gone && t.id != 0) {
            std::erase_if(world.orders.steps, [&](const Step& s) { return s.id == t.id; });
            if (std::erase_if(world.orders.models, [&](const SpawnModel& m) { return m.id == t.id; }) == 0) {
                world.orders.remove.push_back(t.id);
            }
        }
    }
    std::erase_if(i.things, [](const Thing& t) { return t.gone; });
}

// ---- What others need to know ----

bool Services::signals_out(int junction) const {
    return std::ranges::any_of(incidents_, [&](const Incident& i) { return i.what == Happening::broken_light && !i.over && i.junction == junction; });
}

bool Services::holds_up(ThingId passer_by, const Spot& at) {
    constexpr double kSees = 14, kTooNear = 3.5, kLooksFor = 22;
    constexpr std::size_t kCrowd = 9;
    for (Incident& i : incidents_) {
        if (!i.attracts || i.over) {
            continue;
        }
        if (const auto known = i.onlookers.find(passer_by); known != i.onlookers.end()) {
            return known->second > 0;  // counted down in draw_onlookers
        }
        const double away = distance(i.at, at);
        if (away < kSees && away > kTooNear && i.onlookers.size() < kCrowd && hash_at(seed_, static_cast<int>(passer_by), i.number, 0) % 3 != 0) {
            i.onlookers.emplace(passer_by, kLooksFor);
            i.to_turn.emplace_back(passer_by, at);
            return true;
        }
    }
    return false;
}

// Passers-by are moved by Life; here they are only turned round, once.
void Services::draw_onlookers(const ServiceWorld& world, Incident& i) {
    for (const auto& [who, at] : i.to_turn) {
        world.orders.steps.push_back({who, at, static_cast<float>(yaw_to(at, i.at)), 0});
    }
    i.to_turn.clear();
    for (auto& [who, left] : i.onlookers) {
        left -= world.seconds;
    }
}

int Services::people() const {
    int count = 0;
    for (const Incident& i : incidents_) {
        count += static_cast<int>(i.actors.size());
    }
    return count;
}

int Services::people_near(const Spot& at, double reach) const {
    int count = 0;
    for (const Incident& i : incidents_) {
        count += static_cast<int>(std::ranges::count_if(i.actors, [&](const Actor& a) { return distance(a.at, at) < reach; }));
    }
    return count;
}

int Services::things() const {
    int count = 0;
    for (const Incident& i : incidents_) {
        count += static_cast<int>(i.things.size());
    }
    return count;
}

std::vector<Body> Services::road_things() const {
    std::vector<Body> out;
    for (const Incident& i : incidents_) {
        for (const Thing& t : i.things) {
            if (t.on_road) {
                const double turn = t.yaw * std::numbers::pi / 180;
                const bool wide = t.model == own_.props.barrier;
                out.push_back({t.at, -std::sin(turn), std::cos(turn), 0, 0.4, wide ? 2.2 : 0.4});
            }
        }
    }
    return out;
}

std::string Services::summary() const {
    std::string what;
    for (const Incident& i : incidents_) {
        if (!i.over) {
            what += std::format("{}{} at {:.0f} {:.0f}", what.empty() ? "" : ", ", name_of(i.what), i.at.x, i.at.z);
        }
    }
    return std::format("{} at work in public services with {} things; {}", people(), things(), what.empty() ? "all is calm" : what);
}

}  // namespace services
