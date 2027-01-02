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
constexpr double kAsksFrom = 40;     // it never takes a crossing that is as far away as this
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
            // The same junction may touch two pieces of track in a row. So may a street, but where the track comes back to it only
            // later, that is another crossing: whoever took both for one would keep the street shut until then.
            const auto known = std::ranges::find(out, c.key, &Ahead::key);
            const double length = kind(v).whole_length();
            if (c.key < 0 && (to < -length || (known != out.end() && from > known->to + length + kGapBehind))) {
                continue;
            }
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

// Is nobody on it who would be in the tram's way?
bool Traffic::is_clear(const Ahead& crossing, const std::vector<int>& turns) const {
    bool clear = true;
    if (crossing.key >= 0) {
        const auto inside = crossing_.find(crossing.key);
        for (const ThingId id : inside != crossing_.end() ? inside->second : std::vector<ThingId>{}) {
            const Vehicle* other = find(id);
            if (other == nullptr) {
                continue;
            }
            clear = clear && !std::ranges::contains(turns, other->next_turn) && std::ranges::none_of(other->lanes, [&](int on) { return std::ranges::contains(turns, on); });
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
    return clear;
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
    if (!is_clear(crossing, grant.turns)) {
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

// Would its tail still be on the first when its front is at the next?
bool Traffic::comes_soon(const Vehicle& v, const Ahead& crossing, const Ahead& next) const {
    return next.from > crossing.from && next.from < crossing.to + kind(v).whole_length() + kGapBehind;
}

// Somebody may stand across the track so soon after this crossing that the tram would wait for them on it. They may need this
// very crossing to get away, so the tram does not take it yet; but nobody else drives on to the track there.
bool Traffic::next_is_clear(const Vehicle& v, const Ahead& crossing, const std::vector<Ahead>& all) {
    for (const Ahead& next : all) {
        if (next.key < 0 && comes_soon(v, crossing, next) && !is_clear(next, {})) {
            asking_[next.key].push_back({v.id, {}});
            return false;
        }
    }
    return true;
}

// Once it has a crossing, nobody else drives on to the track right behind that either, until the tram has it too.
void Traffic::keep_next_clear(const Vehicle& v, const Ahead& crossing, const std::vector<Ahead>& all) {
    for (const Ahead& next : all) {
        const auto mine = granted_.find(next.key);
        const bool passed = next.to < -kind(v).whole_length();
        if (next.key < 0 && !passed && comes_soon(v, crossing, next) && (mine == granted_.end() || !std::ranges::contains(mine->second, v.id, &Grant::tram))) {
            asking_[next.key].push_back({v.id, {}});
        }
    }
}

// How far a tram may go before a crossing that it does not have yet.
double Traffic::way_for_a_tram(Vehicle& v, std::size_t self, double time, double horizon) {
    for (auto& [key, trams] : asking_) {
        std::erase_if(trams, [&](const Grant& g) { return g.tram == v.id; });
    }
    const std::vector<Ahead> all = crossings_ahead(v);
    for (const Ahead& crossing : all) {
        const double away = crossing.from - kBeforeIt;
        if (away > horizon) {
            break;
        }
        if (crossing.to < -kind(v).whole_length()) {
            continue;
        }
        if (const auto mine = granted_.find(crossing.key); mine != granted_.end() && std::ranges::contains(mine->second, v.id, &Grant::tram)) {
            keep_next_clear(v, crossing, all);
            continue;
        }
        // While it waits here, whoever comes out of this crossing must be able to drive on over the tracks beyond it.
        for (const Ahead& beyond : all) {
            if (beyond.from > crossing.from) {
                std::erase_if(asking_[beyond.key], [&](const Grant& g) { return g.tram == v.id; });
            }
        }
        // Not before it has done with its stop.
        const Lane& l = lane(v.lanes.back());
        const bool stops_first = v.next_stop < l.stops.size() && l.stops[v.next_stop] - v.front < away + kAtTheStop;
        const bool in_time = away < braking_way(v.speed) + v.speed * 0.2 + 3;
        if (stops_first || !in_time || !next_is_clear(v, crossing, all) || !take_crossing(v, self, crossing, time)) {
            return std::max(0.0, away);
        }
        keep_next_clear(v, crossing, all);
    }
    return 1e9;
}

void Traffic::leave_crossings(const Vehicle& v) {
    const double length = kind(v).whole_length();
    const std::vector<Ahead> near = crossings_ahead(v);
    for (auto& [key, trams] : granted_) {
        std::erase_if(trams, [&](const Grant& g) {
            return g.tram == v.id && std::ranges::none_of(near, [&](const Ahead& a) { return a.key == key && a.to > -length && a.from < kAsksFrom; });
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
        // Who stands on a track already when a tram asks for it has to get off, over the next one too.
        const double rear = v.front - kind(v).whole_length();
        if (list == &asking_ && std::ranges::any_of(network_.tracks().cuts(id), [&](const auto& cut) { return v.front > cut.first && rear < cut.second; })) {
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

double Traffic::way_to_stop(Vehicle& v, double seconds) {
    const Lane& l = lane(v.lanes.back());
    if (v.next_stop >= l.stops.size()) {
        return 1e9;
    }
    const double away = l.stops[v.next_stop] - v.front;
    if (v.speed < 0.1 && away < kAtTheStop) {
        v.stood += seconds;
        if (v.stood > kStops + static_cast<double>(v.id % kMoreSeconds)) {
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
