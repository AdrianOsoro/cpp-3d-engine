#include "life/station_people.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <set>

#include "life/cast.hpp"
#include "life/network.hpp"
#include "life/traffic.hpp"
#include "life/walkways.hpp"

namespace {

constexpr double kNear = 110, kGone = 140;   // blocks from a player to a station's people
constexpr double kWaitsAt = 2.9, kInside = 0.9;  // from the track's middle
constexpr double kPlatform = 1;              // above the rails
constexpr std::size_t kExits = 5;
constexpr double kExitsApart = 18;
constexpr double kLetsOut = 4;               // seconds in which people only get off
constexpr double kLastToBoard = 7;           // before the train leaves nobody sets off for a door any more
constexpr int kMostOff = 9;                  // of one train

}  // namespace

struct StationPeople::Order {
    std::string name;
    Spot at;
    std::vector<StationPlan::Floors> floors;
    std::vector<Exit> pavements;
    std::vector<Stop> stops;
};

// Runs beside the game.
StationPeople::Station StationPeople::find_ways(Order order) {
    Station out{order.name, order.at, {}, {}};
    const StationMap map(order.floors);
    for (Stop& stop : order.stops) {
        // Only doors before which somebody can stand.
        std::erase_if(stop.doors, [&](Door& d) {
            const int cell = map.cell_at(d.waits, 1.3);
            if (cell >= 0) {
                d.waits.y = map.place(cell).y;
            }
            return cell < 0;
        });
        if (!stop.doors.empty()) {
            out.stops.push_back(std::move(stop));
        }
    }
    if (out.stops.empty()) {
        return out;
    }
    // The exits: where the ways from the platforms meet the pavements first, not all at the same corner.
    std::map<double, const Exit*> by_length;
    for (const Stop& stop : out.stops) {
        const std::vector<int> ways = map.ways_to(map.cell_at(stop.doors[stop.doors.size() / 2].waits, 1.3));
        for (const Exit& e : order.pavements) {
            if (const auto path = map.path(ways, map.cell_at(e.at, 1.2))) {
                by_length.emplace(path->length(), &e);
            }
        }
        if (!by_length.empty()) {
            break;
        }
    }
    for (const auto& [length, exit] : by_length) {
        if (out.exits.size() < kExits && std::ranges::none_of(out.exits, [&](const Exit& e) { return std::hypot(e.at.x - exit->at.x, e.at.z - exit->at.z) < kExitsApart; })) {
            out.exits.push_back(*exit);
        }
    }
    for (const Exit& exit : out.exits) {
        const std::vector<int> ways = map.ways_to(map.cell_at(exit.at, 1.2));
        for (Stop& stop : out.stops) {
            for (Door& d : stop.doors) {
                auto path = map.path(ways, map.cell_at(d.waits, 1.3));
                d.out.push_back(path && path->points.size() > 1 ? std::make_shared<const Path>(std::move(*path)) : nullptr);
            }
        }
    }
    for (Stop& stop : out.stops) {
        std::erase_if(stop.doors, [](const Door& d) { return std::ranges::none_of(d.out, [](const auto& p) { return p != nullptr; }); });
    }
    std::erase_if(out.stops, [](const Stop& s) { return s.doors.empty(); });
    return out;
}

void StationPeople::look_for_stations(Scene& scene, const Railway& railway) {
    if (coming_.valid()) {
        if (coming_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            Station station = coming_.get();
            // Those who are on a way that is no longer known go home.
            std::erase_if(people_, [&](const Person& p) {
                if (p.station == station.name) {
                    scene.orders.remove.push_back(p.who.id);
                }
                return p.station == station.name;
            });
            const std::string name = station.name;
            stations_.insert_or_assign(name, std::move(station));
        }
        return;
    }
    if (railway.settling() || railway.version() == 0) {
        return;
    }
    if (version_ != railway.version()) {
        version_ = railway.version();
        known_.clear();
    }
    std::map<std::string, std::vector<const StationPlan::Floors*>> near;
    for (const Viewer& v : scene.viewers) {
        for (const double ox : {-256.0, 0.0, 256.0}) {
            for (const double oz : {-256.0, 0.0, 256.0}) {
                const StationPlan* plan = scene.network.stations(region_of(v.at.x + ox, v.at.z + oz));
                for (std::size_t i = 0; plan != nullptr && i < plan->stations.size(); ++i) {
                    auto& parts = near[plan->stations[i].station];
                    if (!std::ranges::contains(parts, &plan->stations[i])) {
                        parts.push_back(&plan->stations[i]);
                    }
                }
            }
        }
    }
    for (const auto& [name, parts] : near) {
        const auto known = known_.find(name);
        if (known != known_.end() && known->second >= parts.size()) {
            continue;
        }
        known_[name] = parts.size();
        Order order{name, parts.front()->at, {}, {}, {}};
        std::set<std::pair<int, int>> places;
        for (const std::shared_ptr<const Route>& route : railway.routes(0)) {
            for (const RailStop& s : route->stops) {
                const double length = train_kinds()[0].length();
                const Spot middle = route->path.at(s.front - length / 2).at;
                if (s.station != name || !places.insert({static_cast<int>(std::lround(middle.x / 3)), static_cast<int>(std::lround(middle.z / 3))}).second) {
                    continue;
                }
                Stop stop{middle, {}};
                for (const double back : train_doors(0)) {
                    const Pose p = route->path.at(s.front - back);
                    const double rx = -p.along_z * s.side, rz = p.along_x * s.side;
                    const auto beside = [&](double off) { return Spot{p.at.x + rx * off, p.at.y + kPlatform, p.at.z + rz * off}; };
                    stop.doors.push_back({beside(kInside), beside(kWaitsAt), {}});
                }
                order.stops.push_back(std::move(stop));
            }
        }
        if (order.stops.empty()) {
            continue;
        }
        for (const StationPlan::Floors* f : parts) {
            order.floors.push_back(*f);
        }
        const auto& ways = scene.walkways.all();
        for (std::size_t w = 0; w < ways.size(); ++w) {
            if (ways[w].crossing) {
                continue;
            }
            for (double s = 3; s < ways[w].path.length() - 3; s += 8) {
                const Spot at = ways[w].path.at(s).at;
                if (std::ranges::any_of(parts, [&](const StationPlan::Floors* f) { return at.x > f->x0 && at.z > f->z0 && at.x < f->x0 + f->width && at.z < f->z0 + f->depth; })) {
                    order.pavements.push_back({static_cast<int>(w), s, at});
                }
            }
        }
        coming_ = std::async(std::launch::async, [order = std::move(order)]() mutable { return find_ways(std::move(order)); });
        return;
    }
}

void StationPeople::wait() const {
    if (coming_.valid()) {
        coming_.wait();
    }
}

bool StationPeople::move(Scene& scene, Person& p, const Spot& to, double pace) {
    Pose& pose = p.who.pose;
    const double dx = to.x - pose.at.x, dz = to.z - pose.at.z, away = std::hypot(dx, dz), step = pace * scene.seconds;
    if (away > 1e-6) {
        pose.along_x = dx / away;
        pose.along_z = dz / away;
    }
    const double t = away > step ? step / away : 1;
    pose.at = {pose.at.x + dx * t, pose.at.y + (to.y - pose.at.y) * t, pose.at.z + dz * t};
    scene.orders.steps.push_back({p.who.id, pose.at, yaw_of(pose.along_x, pose.along_z), 0});
    return t == 1;
}

void StationPeople::come_in(Scene& scene, const Station& station) {
    for (std::size_t e = 0; e < station.exits.size() && people_.size() < kMost; ++e) {
        const Exit& exit = station.exits[e];
        if (!rng_.chance(0.35 * scene.seconds)) {
            continue;
        }
        const std::size_t stop = static_cast<std::size_t>(rng_.range(0, static_cast<double>(station.stops.size()) - 1e-6)), door = static_cast<std::size_t>(rng_.range(0, static_cast<double>(station.stops[stop].doors.size()) - 1e-6));
        const auto& way = station.stops[stop].doors[door].out[e];
        const bool taken = std::ranges::any_of(people_, [&](const Person& p) { return p.station == station.name && p.stop == stop && p.door == door && (p.does == Person::Does::comes || p.does == Person::Does::waits); });
        if (way == nullptr || taken) {
            continue;
        }
        if (std::optional<Passerby> who = scene.take_walker(exit.way, exit.along - 2, exit.along + 2)) {
            people_.push_back({std::move(*who), Person::Does::comes, station.name, stop, door, e, way->length(), 0});
        }
    }
}

void StationPeople::serve(Scene& scene, const Railway& railway, const Station& station) {
    for (const Train& t : railway.trains()) {
        if (!t.doors_open || t.kind != 0) {
            continue;
        }
        const Spot middle = t.route->path.at(t.front - train_kinds()[0].length() / 2).at;
        for (std::size_t s = 0; s < station.stops.size(); ++s) {
            const Stop& stop = station.stops[s];
            if (std::hypot(stop.middle.x - middle.x, stop.middle.z - middle.z) > 3 || std::abs(stop.middle.y - middle.y) > 3) {
                continue;
            }
            if (t.stood > kLetsOut && t.stays - t.stood > kLastToBoard) {
                for (Person& p : people_) {
                    if (p.station == station.name && p.stop == s && p.does == Person::Does::waits) {
                        p.does = Person::Does::boards;
                        p.since = 0;
                    }
                }
            }
            if (emptied_.contains(t.number)) {
                continue;
            }
            emptied_[t.number] = 0;
            const int off = static_cast<int>(rng_.range(3, kMostOff + 0.99));
            for (int i = 0; i < off && people_.size() < kMost && scene.room_for_people(stop.middle); ++i) {
                const std::size_t d = static_cast<std::size_t>(rng_.range(0, static_cast<double>(stop.doors.size()) - 1e-6)), e = static_cast<std::size_t>(rng_.range(0, static_cast<double>(station.exits.size()) - 1e-6));
                const Door& door = stop.doors[d];
                const bool used = std::ranges::any_of(people_, [&](const Person& p) { return p.station == station.name && p.stop == s && p.door == d && p.does == Person::Does::alights; });
                if (door.out[e] == nullptr || used) {
                    continue;
                }
                Person p;
                do {
                    p.who.stroller = pick_stroller(Setting::city, Climate::mild, rng_);
                } while (p.who.stroller.who.type == "villager");  // Melbourne has none
                p.who.stroller.followers.clear();
                p.who.id = scene.take_ids(1);
                p.who.pose.at = door.inside;
                p.does = Person::Does::alights;
                p.station = station.name;
                p.stop = s;
                p.door = d;
                p.exit = e;
                scene.orders.mobs.push_back({p.who.id, p.who.stroller.who.type, Mind::none, p.who.stroller.who.options, door.inside, 0});
                people_.push_back(std::move(p));
                ++alighted_;
            }
        }
    }
}

// One step of somebody's life at a station; false when it is over.
bool StationPeople::live(Scene& scene, Person& p) {
    if (scene.lost(p.who.id)) {
        return false;
    }
    if (scene.nearest_viewer(p.who.pose.at.x, p.who.pose.at.z) > kGone) {
        scene.orders.remove.push_back(p.who.id);
        return false;
    }
    const Station& station = stations_.at(p.station);
    const Door& door = station.stops[p.stop].doors[p.door];
    const Path& way = *door.out[p.exit];
    const double pace = std::clamp(p.who.stroller.pace, 0.9, 2.0);
    p.since += scene.seconds;
    switch (p.does) {
        case Person::Does::comes:
            p.along = std::max(0.0, p.along - pace * scene.seconds);
            if (move(scene, p, way.at(p.along).at, pace * 1.3) && p.along == 0) {
                p.does = Person::Does::waits;
                p.since = 0;
            }
            return true;
        case Person::Does::waits: {
            // They look towards the track.
            Pose& pose = p.who.pose;
            const double dx = door.inside.x - door.waits.x, dz = door.inside.z - door.waits.z, away = std::hypot(dx, dz);
            if (std::abs(pose.along_x * dx + pose.along_z * dz - away) > 0.01) {
                pose.along_x = dx / away;
                pose.along_z = dz / away;
                scene.orders.steps.push_back({p.who.id, pose.at, yaw_of(pose.along_x, pose.along_z), 0});
            }
            return true;
        }
        case Person::Does::boards:
            // The one who gets off here goes first.
            if (std::ranges::any_of(people_, [&](const Person& o) { return o.does == Person::Does::alights && o.station == p.station && o.stop == p.stop && o.door == p.door; })) {
                return true;
            }
            if (move(scene, p, door.inside, 1.3)) {
                scene.orders.remove.push_back(p.who.id);
                ++boarded_;
                return false;
            }
            return true;
        case Person::Does::alights: {
            // Past whoever waits there.
            const Spot first = way.at(std::min(1.0, way.length())).at;
            if (move(scene, p, {(door.waits.x + first.x) / 2, door.waits.y, (door.waits.z + first.z) / 2}, 1.3)) {
                p.does = Person::Does::goes;
                p.along = std::min(1.0, way.length());
            }
            return true;
        }
        case Person::Does::goes: {
            p.along = std::min(way.length(), p.along + pace * scene.seconds);
            if (!move(scene, p, way.at(p.along).at, pace * 1.3) || p.along < way.length()) {
                return true;
            }
            const Exit& exit = station.exits[p.exit];
            Passerby& w = p.who;
            w.way = exit.way;
            w.along = exit.along;
            w.setting = scene.walkways.all()[static_cast<std::size_t>(exit.way)].setting;
            w.direction = w.id % 2 == 0 ? 1 : -1;
            w.aside = 0.2;
            return !scene.give_walker(w);  // once there is room for them on the pavement
        }
    }
    return true;
}

void StationPeople::step(Scene& scene, const Railway& railway) {
    look_for_stations(scene, railway);
    std::set<int> standing;
    for (const Train& t : railway.trains()) {
        if (t.doors_open) {
            standing.insert(t.number);
        }
    }
    std::erase_if(emptied_, [&](const auto& e) { return !standing.contains(e.first); });
    for (const auto& [name, station] : stations_) {
        if (station.stops.empty() || station.exits.empty() || scene.nearest_viewer(station.at.x, station.at.z) > kNear + 120) {
            continue;
        }
        serve(scene, railway, station);
        come_in(scene, station);
    }
    std::vector<bool> stays;
    for (Person& p : people_) {
        stays.push_back(live(scene, p));
    }
    std::size_t i = 0;
    std::erase_if(people_, [&](const Person&) { return !stays[i++]; });
}

std::string StationPeople::summary() const {
    return people_.empty() ? "" : std::format("{} people at stations ({} got on, {} off)", people_.size(), boarded_, alighted_);
}
