#include "life/stops.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "life/network.hpp"
#include "life/traffic.hpp"
#include "life/walkways.hpp"

namespace transit {

namespace {

constexpr double kSeen = 64, kGone = 90;
constexpr double kElbows = 0.75;
constexpr double kHurry = 2.2;          // blocks a second, to a door

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

double seen_from(const Scene& scene, const Spot& at, double ceiling) {
    double best = 1e9;
    for (const Viewer& v : scene.viewers) {
        if (v.at.y <= ceiling) {
            best = std::min(best, flat(v.at, at));
        }
    }
    return best;
}

}  // namespace

double rush(double hour) {
    const auto bump = [&](double at, double wide) { return std::exp(-std::pow((hour - at) / wide, 2)); };
    return std::clamp(0.12 + (hour > 5.5 && hour < 23 ? 0.33 : 0.0) + 0.55 * bump(8, 1.3) + 0.55 * bump(17.5, 1.7), 0.0, 1.0);
}

Spot StopPlace::at(double along, double back) const { return {lerp(from.x, to.x, along) + away_x * back, lerp(from.y, to.y, along), lerp(from.z, to.z, along) + away_z * back}; }

int Stops::add(StopPlace place) {
    stops_.push_back({std::move(place)});
    return static_cast<int>(stops_.size()) - 1;
}

int Stops::waiting_at(int stop) const {
    return static_cast<int>(std::ranges::count_if(people_, [&](const Person& p) { return p.stop == stop && p.does == Person::Does::waits; }));
}

// New people come to wait, where nobody sees them appear.
void Stops::fill(Scene& scene, std::size_t index) {
    Stop& stop = stops_[index];
    const int id = static_cast<int>(index);
    if (scene.time < stop.again || waiting_at(id) >= std::lround(stop.place.busy * rush(scene.hour))) {
        return;
    }
    stop.again = scene.time + rng_.range(0.3, 2.5);
    const Spot at = stop.place.at(rng_.range(0.04, 0.96), rng_.range(0.3, std::max(0.4, stop.place.depth)));
    if (!scene.is_built(at.x, at.z) || !scene.may_appear(at) || !scene.room_for_people(at) || std::ranges::any_of(people_, [&](const Person& p) { return flat(p.at, at) < kElbows; })) {
        return;
    }
    Stroller who = pick_stroller(Setting::city, scene.network.atlas().climate(at.x, at.z), rng_);
    // Most look at the road or the rails, some along it.
    const double turn = rng_.chance(0.7) ? rng_.range(-25, 25) : rng_.range(-100, 100);
    const Person person{scene.take_ids(1), id, Person::Does::waits, std::move(who.who), who.pace, at, yaw_of(-stop.place.away_x, -stop.place.away_z) + static_cast<float>(turn), {}, rng_.range(4, 20), 0};
    scene.orders.mobs.push_back({person.id, person.who.type, Mind::none, person.who.options, person.at, person.yaw});
    people_.push_back(person);
}

void Stops::serve(Scene& scene, const Berth& berth) {
    Stop& stop = stops_[static_cast<std::size_t>(berth.stop)];
    if (berth.doors.empty()) {
        return;
    }
    const auto nearest_door = [&](const Spot& at) { return *std::ranges::min_element(berth.doors, {}, [&](const Spot& d) { return flat(d, at); }); };
    if (stop.served != berth.vehicle || scene.time - stop.served_since > berth.since + 1) {
        stop.served = berth.vehicle;
        stop.served_since = scene.time;
        // Those inside get off first.
        const StopPlace& place = stop.place;
        const int off = static_cast<int>(std::lround(rng_.range(0.1, 0.8) * place.busy * rush(scene.hour)));
        for (int i = 0; i < off; ++i) {
            const Spot door = rng_.of(berth.doors);
            if (!scene.room_for_people(door) || seen_from(scene, door, place.ceiling) > kSeen) {
                break;
            }
            Stroller who = pick_stroller(Setting::city, scene.network.atlas().climate(door.x, door.z), rng_);
            Person person{0, berth.stop, Person::Does::leaves, std::move(who.who), who.pace, door, yaw_of(place.away_x, place.away_z), {}, 0.3 + i * 0.7 / static_cast<double>(berth.doors.size()), berth.vehicle};
            const double back = place.depth + rng_.range(0.1, 0.5);
            person.way.push_back({door.x + place.away_x * back, door.y, door.z + place.away_z * back});
            people_.push_back(std::move(person));
        }
    }
    for (Person& p : people_) {
        if (p.does != Person::Does::waits || p.stop != berth.stop || p.vehicle == berth.vehicle) {
            continue;
        }
        const Spot door = nearest_door(p.at);
        if (flat(door, p.at) / kHurry + 1.5 > berth.left || berth.since < 1.2) {
            continue;
        }
        p.vehicle = berth.vehicle;  // it has made up its mind about this one
        if (rng_.chance(0.8)) {
            p.does = Person::Does::boards;
            p.rest = rng_.range(0, 1.5);
            p.way = {door};
        }
    }
}

// Along the platform to its way out, or along the pavement and round the block.
void Stops::walk_off(const Scene& scene, Person& person) {
    person.does = Person::Does::walks_off;
    const StopPlace& place = stops_[static_cast<std::size_t>(person.stop)].place;
    if (!place.way_out.empty()) {
        for (const Spot& p : place.way_out) {
            person.way.push_back({p.x + rng_.range(-0.4, 0.4), p.y, p.z + rng_.range(-0.4, 0.4)});
        }
        return;
    }
    const RegionKey region = region_of(person.at.x, person.at.z);
    const Walkway* nearest = nullptr;
    double best = 9, from = 0;
    for (const Stretch& s : scene.walkways.stretches(region)) {
        const Walkway& way = scene.walkways.all()[static_cast<std::size_t>(s.lane)];
        if (way.junction >= 0 || flat(s.middle, person.at) > 20) {
            continue;
        }
        for (double t = s.from; t <= s.to; t += 1) {
            if (const double away = flat(way.path.at(t).at, person.at); away < best) {
                best = away;
                nearest = &way;
                from = t;
            }
        }
    }
    if (nearest == nullptr) {
        return;
    }
    const bool forwards = rng_.chance(0.5);
    const double aside = rng_.range(-0.4, 0.4);
    for (double t = from; t > 0 && t < nearest->path.length(); t += forwards ? 2 : -2) {
        const Pose pose = nearest->path.at(t);
        person.way.push_back({pose.at.x - pose.along_z * aside, pose.at.y, pose.at.z + pose.along_x * aside});
    }
}

// One step along its way; false when it has arrived.
bool Stops::move(Scene& scene, Person& person) {
    double left = (person.does == Person::Does::boards ? std::max(kHurry, person.pace) : person.pace) * scene.seconds;
    const Spot before = person.at;
    while (!person.way.empty() && left > 0) {
        const Spot& goal = person.way.front();
        const double away = flat(goal, person.at);
        if (away <= left) {
            person.at = goal;
            person.way.erase(person.way.begin());
            left -= away;
        } else {
            const double t = left / away;
            person.at = {lerp(person.at.x, goal.x, t), goal.y, lerp(person.at.z, goal.z, t)};
            left = 0;
        }
    }
    if (const double moved = flat(before, person.at); moved > 1e-3) {
        person.yaw = yaw_of((person.at.x - before.x) / moved, (person.at.z - before.z) / moved);
        scene.orders.steps.push_back({person.id, person.at, person.yaw, 0});
    }
    return !person.way.empty();
}

void Stops::step(Scene& scene, const std::vector<Berth>& berths) {
    for (std::size_t i = 0; i < stops_.size(); ++i) {
        if (seen_from(scene, stops_[i].place.at(0.5, 0), stops_[i].place.ceiling) < kSeen) {
            fill(scene, i);
        }
    }
    for (const Berth& berth : berths) {
        serve(scene, berth);
    }
    for (std::size_t i = people_.size(); i-- > 0;) {
        Person& p = people_[i];
        const auto take_away = [&](bool there) {
            if (there && p.id != 0) {
                scene.orders.remove.push_back(p.id);
            }
            people_.erase(people_.begin() + static_cast<std::ptrdiff_t>(i));
        };
        if (p.id != 0 && (scene.lost(p.id) || seen_from(scene, p.at, stops_[static_cast<std::size_t>(p.stop)].place.ceiling) > kGone)) {
            take_away(true);
            continue;
        }
        p.rest -= scene.seconds;
        switch (p.does) {
            case Person::Does::waits:
                if (p.rest <= 0) {
                    p.rest = rng_.range(5, 25);
                    p.yaw += static_cast<float>(rng_.range(-35, 35));
                    scene.orders.steps.push_back({p.id, p.at, p.yaw, 0});
                }
                break;
            case Person::Does::boards:
                if (p.rest <= 0 && !move(scene, p)) {
                    ++boarded_;
                    take_away(true);
                }
                break;
            case Person::Does::leaves:
                if (p.rest > 0) {
                    break;
                }
                if (p.id == 0) {
                    p.id = scene.take_ids(1);
                    ++left_;
                    scene.orders.mobs.push_back({p.id, p.who.type, Mind::none, p.who.options, p.at, p.yaw});
                } else if (!move(scene, p)) {
                    walk_off(scene, p);
                }
                break;
            case Person::Does::walks_off:
                if (!move(scene, p)) {
                    // It has come to the end of what it knows. It stands about until nobody looks.
                    if (scene.may_appear(p.at)) {
                        take_away(true);
                    }
                }
                break;
        }
    }
}

}  // namespace transit
