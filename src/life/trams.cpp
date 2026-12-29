// How trams and the other traffic share the road: a tram asks for each crossing before it drives onto it, waits for its
// signal like all others, and stops where people get on.
#include <algorithm>
#include <cmath>

#include "life/places.hpp"
#include "life/traffic.hpp"

namespace {

constexpr double kBrake = 4;         // blocks/s^2, as in traffic.cpp
constexpr double kBeforeIt = 0.5;    // between the front of a waiting tram and the crossing
constexpr double kGapBehind = 2.5;   // left free behind a tram that has crossed
constexpr double kStops = 12;        // seconds, and up to so many more:
constexpr int kMoreSeconds = 7;
constexpr double kLongestStop = 30;  // when it waits for the one before it to get ahead
constexpr double kAtTheStop = 14;    // a tram that has to wait this close before its stop lets people on right there

double braking_way(double speed) { return speed * speed / (2 * kBrake); }

}  // namespace

// Each crossing on the way it will take, from its tail to beyond the next junction of the tracks.
std::vector<Traffic::Ahead> Traffic::crossings_ahead(const Vehicle& v) const {
    std::vector<int> route(v.lanes.begin(), v.lanes.end());
    if (lane(route.back()).is_turn()) {
        route.push_back(lane(route.back()).to);
    } else if (v.next_turn >= 0) {
        route.push_back(v.next_turn);
        route.push_back(lane(v.next_turn).to);
    }
    double start = -v.front;  // of the lane under its front, as seen from there
    for (std::size_t i = 0; i + 1 < v.lanes.size(); ++i) {
        start -= lane(v.lanes[i]).end;
    }
    std::vector<Ahead> out;
    for (const int id : route) {
        for (const TrackCrossing& c : network_.tracks().crossings(id)) {
            const double from = start + c.from, to = start + c.to;
            // The same junction may touch two pieces of track in a row.
            const auto known = std::ranges::find(out, c.key, &Ahead::key);
            if (known == out.end()) {
                out.push_back({c.key, from, to, {&c}});
            } else {
                known->from = std::min(known->from, from);
                known->to = std::max(known->to, to);
                known->parts.push_back(&c);
            }
        }
        start += lane(id).end;
    }
    std::ranges::stable_sort(out, {}, &Ahead::from);
    return out;
}

// Would it come in the way of a tram that is on this crossing or about to enter it?
bool Traffic::tram_comes(int key, int turn) const {
    for (const auto* list : {&granted_, &asking_}) {
        const auto found = list->find(key);
        if (found != list->end() && std::ranges::any_of(found->second, [&](const Grant& g) { return std::ranges::contains(g.turns, turn); })) {
            return true;
        }
    }
    return false;
}

bool Traffic::take_crossing(Vehicle& v, std::size_t self, const Ahead& crossing, double time) {
    const double length = kind(v).whole_length();
    Grant grant{v.id, {}};
    for (const TrackCrossing* part : crossing.parts) {
        grant.turns.insert(grant.turns.end(), part->turns.begin(), part->turns.end());
    }
    if (crossing.key >= 0) {
        const Junction& junction = network_.junctions()[static_cast<std::size_t>(crossing.key)];
        if (junction.signals) {
            const Lane& l = lane(v.lanes.back());
            const Pose here = l.path.at(std::min(l.end, v.front + std::max(0.0, crossing.from)));
            if (lamp_for(junction.phase(time), std::abs(here.along_x) > std::abs(here.along_z)) != Lamp::green) {
                return false;
            }
        }
    }
    // Room for all of it on the other side, so that it never stands across the street.
    if (free_way(v, self, crossing.to + length + kGapBehind + 1) < crossing.to + length + kGapBehind) {
        return false;
    }
    bool clear = true;
    if (crossing.key >= 0) {
        for (const ThingId id : crossing_[crossing.key]) {
            const Vehicle* other = find(id);
            if (other == nullptr) {
                continue;
            }
            clear = clear && !std::ranges::contains(grant.turns, other->next_turn) && std::ranges::none_of(other->lanes, [&](int on) { return std::ranges::contains(grant.turns, on); });
        }
    } else if (const auto on = on_lane_.find(-1 - crossing.key); on != on_lane_.end()) {
        for (const Taken& other : on->second) {
            for (const TrackCrossing* part : crossing.parts) {
                // Whoever has stopped for this tram stands right before the track, and stays there; see clear_of_tracks.
                const double speed = vehicles_[other.vehicle].speed;
                const bool waits = speed < 0.05 && other.front < part->lane_from;
                clear = clear && (other.rear > part->lane_to || waits || other.front < part->lane_from - braking_way(speed) - 1);
            }
        }
    }
    if (!clear) {
        asking_[crossing.key].push_back(std::move(grant));  // nobody else drives onto it now
        return false;
    }
    // Where the tracks part or cross on this very crossing, it needs both or none.
    const Lane& l = lane(v.lanes.back());
    if (!l.is_turn() && !v.may_cross && v.next_turn >= 0 && l.end - v.front < crossing.to && !try_to_cross(v, time)) {
        return false;
    }
    granted_[crossing.key].push_back(std::move(grant));
    return true;
}

// How far a tram may go before a crossing that it does not have yet.
double Traffic::way_for_a_tram(Vehicle& v, std::size_t self, double time, double horizon) {
    for (auto& [key, trams] : asking_) {
        std::erase_if(trams, [&](const Grant& g) { return g.tram == v.id; });
    }
    for (const Ahead& crossing : crossings_ahead(v)) {
        const double away = crossing.from - kBeforeIt;
        if (away > horizon) {
            break;
        }
        const auto mine = granted_.find(crossing.key);
        if (crossing.to < -kind(v).whole_length() || (mine != granted_.end() && std::ranges::contains(mine->second, v.id, &Grant::tram))) {
            continue;
        }
        // Not before it has done with its stop.
        const Lane& l = lane(v.lanes.back());
        const bool stops_first = v.next_stop < l.stops.size() && l.stops[v.next_stop] - v.front < away + kAtTheStop;
        const bool in_time = away < braking_way(v.speed) + v.speed * 0.2 + 3;
        if (stops_first || !in_time || !take_crossing(v, self, crossing, time)) {
            return std::max(0.0, away);
        }
    }
    return 1e9;
}

void Traffic::leave_crossings(const Vehicle& v) {
    const double length = kind(v).whole_length();
    const std::vector<Ahead> near = crossings_ahead(v);
    for (auto& [key, trams] : granted_) {
        std::erase_if(trams, [&](const Grant& g) {
            return g.tram == v.id && std::ranges::none_of(near, [&](const Ahead& a) { return a.key == key && a.to > -length; });
        });
    }
}

// Before a track that cuts across its lane, while a tram has it.
double Traffic::clear_of_tracks(const Vehicle& v) const {
    const int id = v.lanes.back();
    double room = 1e9;
    if (network_.tracks().cuts(id).empty() || (!granted_.contains(-1 - id) && !asking_.contains(-1 - id))) {
        return room;
    }
    for (const auto* list : {&granted_, &asking_}) {
        const auto found = list->find(-1 - id);
        if (found == list->end() || found->second.empty()) {
            continue;
        }
        for (const auto& [from, to] : network_.tracks().cuts(id)) {
            if (v.front < from) {
                room = std::min(room, from - v.front - 0.3);
            }
        }
    }
    return room;
}

// On a track that ends only one tram at a time drives in and out. Those that are on their way in count as well.
bool Traffic::platform_is_free(int lane_id, ThingId except) const {
    int in = lane_id;
    if (lane(in).turns_back < 0) {
        const auto found = std::ranges::find(network_.lanes(), lane_id, &Lane::turns_back);
        if (found == network_.lanes().end()) {
            return true;
        }
        in = static_cast<int>(found - network_.lanes().begin());
    }
    const int out = lane(in).turns_back;
    return std::ranges::none_of(vehicles_, [&](const Vehicle& v) {
        const bool comes = v.may_cross && v.next_turn >= 0 && lane(v.next_turn).to == in;
        return v.id != except && (comes || std::ranges::any_of(v.lanes, [&](int id) { return id == in || id == out || (lane(id).is_turn() && lane(id).to == in); }));
    });
}

// The driver walks to the other end.
void Traffic::turn_back(Vehicle& v) {
    const Lane& in = lane(v.lanes.back());
    v.front = in.end - (v.front - kind(v).whole_length());
    v.lanes = {in.turns_back};
    v.next_stop = lane(in.turns_back).stops.size();
    v.next_turn = -1;
    v.may_cross = false;
    v.backwards = !v.backwards;
}

bool Traffic::another_goes_before(const Vehicle& v) const {
    constexpr double kTooNear = 110, kSameStreet = 8, kSameWay = 0.7;
    const Pose own = lane(v.lanes.back()).path.at(v.front);
    return std::ranges::any_of(vehicles_, [&](const Vehicle& other) {
        if (other.id == v.id || !is_tram(other)) {
            return false;
        }
        const Pose its = lane(other.lanes.back()).path.at(other.front);
        const double dx = its.at.x - own.at.x, dz = its.at.z - own.at.z, ahead = dx * own.along_x + dz * own.along_z;
        return ahead > 0 && ahead < kTooNear && std::abs(dz * own.along_x - dx * own.along_z) < kSameStreet && own.along_x * its.along_x + own.along_z * its.along_z > kSameWay;
    });
}

double Traffic::way_to_stop(Vehicle& v, double seconds) {
    const Lane& l = lane(v.lanes.back());
    if (v.next_stop >= l.stops.size()) {
        return 1e9;
    }
    const double away = l.stops[v.next_stop] - v.front;
    if (v.speed < 0.1 && away < kAtTheStop) {
        v.stood += seconds;
        // Behind another tram it waits a little longer, so that they do not come in bunches.
        const bool waits = l.turns_back < 0 && v.stood < kLongestStop && another_goes_before(v);
        if (v.stood > kStops + static_cast<double>(v.id % kMoreSeconds) && !waits) {
            ++v.next_stop;
            v.stood = 0;
            if (l.turns_back >= 0) {
                turn_back(v);
                return 0;
            }
            return 1e9;
        }
    }
    return std::max(0.0, away);
}
