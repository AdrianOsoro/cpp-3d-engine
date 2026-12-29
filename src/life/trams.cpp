// How trams and the other traffic share the road: a tram asks for each crossing before it drives onto it, waits for its
// signal like all others, and stops where people get on.
#include <algorithm>
#include <cmath>
#include <ranges>
#include <span>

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

// The lanes it is on and will take next, each with its beginning as seen from the front of the vehicle.
std::vector<std::pair<int, double>> Traffic::route_ahead(const Vehicle& v) const {
    std::vector<int> route(v.lanes.begin(), v.lanes.end());
    if (lane(route.back()).is_turn()) {
        route.push_back(lane(route.back()).to);
    } else if (v.next_turn >= 0) {
        route.push_back(v.next_turn);
        route.push_back(lane(v.next_turn).to);
    }
    double start = -v.front;
    for (std::size_t i = 0; i + 1 < v.lanes.size(); ++i) {
        start -= lane(v.lanes[i]).end;
    }
    std::vector<std::pair<int, double>> out;
    for (const int id : route) {
        out.emplace_back(id, start);
        start += lane(id).end;
    }
    return out;
}

// Each crossing on the way it will take, from its tail to beyond the next junction of the tracks.
std::vector<Traffic::Ahead> Traffic::crossings_ahead(const Vehicle& v) const {
    std::vector<Ahead> out;
    for (const auto& [id, start] : route_ahead(v)) {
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
    }
    std::ranges::stable_sort(out, {}, &Ahead::from);
    return out;
}

// Would it come in the way of a tram that is on this crossing or about to enter it? Whoever already stands on the track, before
// this junction, has to get away from there, so a tram that is still waiting doesn't stop them.
bool Traffic::tram_comes(int key, int turn, const Vehicle& v) const {
    const bool on_the_track = std::ranges::any_of(network_.tracks().cuts(v.lanes.back()), [&](const auto& cut) { return v.front > cut.first && v.front - kind(v).whole_length() < cut.second; });
    for (const auto* list : {&granted_, &asking_}) {
        if (on_the_track && list == &asking_) {
            continue;
        }
        const auto found = list->find(key);
        if (found != list->end() && std::ranges::any_of(found->second, [&](const Grant& g) { return std::ranges::contains(g.turns, turn); })) {
            return true;
        }
    }
    return false;
}

bool Traffic::is_clear_for_a_tram(const Ahead& crossing, const std::vector<int>& turns) const {
    if (crossing.key >= 0) {
        const auto inside = crossing_.find(crossing.key);
        return inside == crossing_.end() || std::ranges::none_of(inside->second, [&](ThingId id) {
            const Vehicle* other = find(id);
            return other != nullptr && (std::ranges::contains(turns, other->next_turn) || std::ranges::any_of(other->lanes, [&](int on) { return std::ranges::contains(turns, on); }));
        });
    }
    const auto on = on_lane_.find(-1 - crossing.key);
    return on == on_lane_.end() || std::ranges::all_of(on->second, [&](const Taken& other) {
        return std::ranges::all_of(crossing.parts, [&](const TrackCrossing* part) {
            // Whoever has stopped for this tram stands right before the track, and stays there; see clear_of_tracks.
            const double speed = vehicles_[other.vehicle].speed;
            const bool waits = speed < 0.05 && other.front < part->lane_from;
            return other.rear > part->lane_to || waits || other.front < part->lane_from - braking_way(speed) - 1;
        });
    });
}

// Takes all of these or none. They lie on each other: with only the first, it could stand there and wait for somebody on the
// second, who waits for it to leave the first.
bool Traffic::take_crossings(Vehicle& v, std::size_t self, std::span<const Ahead> crossings, double time) {
    const double length = kind(v).whole_length();
    double end = 0;
    std::vector<Grant> grants;
    for (const Ahead& crossing : crossings) {
        end = std::max(end, crossing.to);
        Grant& grant = grants.emplace_back(v.id, std::vector<int>{});
        for (const TrackCrossing* part : crossing.parts) {
            grant.turns.insert(grant.turns.end(), part->turns.begin(), part->turns.end());
        }
        if (crossing.key < 0) {
            continue;
        }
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
    if (free_way(v, self, end + length + kGapBehind + 1) < end + length + kGapBehind) {
        return false;
    }
    bool clear = true;
    for (std::size_t i = 0; i < crossings.size(); ++i) {
        clear = clear && is_clear_for_a_tram(crossings[i], grants[i].turns);
    }
    if (!clear) {
        for (std::size_t i = 0; i < crossings.size(); ++i) {
            asking_[crossings[i].key].push_back(std::move(grants[i]));  // nobody else drives onto it now
        }
        return false;
    }
    // Where the tracks part or cross on this very crossing, it needs both or none.
    const Lane& l = lane(v.lanes.back());
    if (!l.is_turn() && !v.may_cross && v.next_turn >= 0 && l.end - v.front < end && !try_to_cross(v, time)) {
        return false;
    }
    for (std::size_t i = 0; i < crossings.size(); ++i) {
        granted_[crossings[i].key].push_back(std::move(grants[i]));
    }
    return true;
}

// People walk over the track just before a crossing. A tram that waits there would stand in their way, and they in its way:
// it waits before all of them, unless it is among them already.
double Traffic::before_walkers(const Vehicle& v, double away) const {
    constexpr double kAlready = 0.3, kNose = 1;
    const auto route = route_ahead(v);
    for (const auto& [id, start] : route | std::views::reverse) {
        for (const auto& [from, to] : lane(id).walked | std::views::reverse) {
            const double here = start + from - kBeforeIt;
            if (here < away && start + to > away - kNose && here > -kAlready) {
                away = here;
            }
        }
    }
    return away;
}

// How far a tram may go before a crossing that it does not have yet.
double Traffic::way_for_a_tram(Vehicle& v, std::size_t self, double time, double horizon) {
    for (auto& [key, trams] : asking_) {
        std::erase_if(trams, [&](const Grant& g) { return g.tram == v.id; });
    }
    const std::vector<Ahead> ahead = crossings_ahead(v);
    const auto has = [&](const Ahead& crossing) {
        const auto mine = granted_.find(crossing.key);
        return mine != granted_.end() && std::ranges::contains(mine->second, v.id, &Grant::tram);
    };
    for (std::size_t i = 0; i < ahead.size(); ++i) {
        const Ahead& crossing = ahead[i];
        const double away = before_walkers(v, crossing.from - kBeforeIt);
        if (away > horizon) {
            break;
        }
        if (crossing.to < -kind(v).whole_length() || has(crossing)) {
            continue;
        }
        // Not before it has done with its stop.
        const Lane& l = lane(v.lanes.back());
        const bool stops_first = v.next_stop < l.stops.size() && l.stops[v.next_stop] - v.front < away + kAtTheStop;
        const bool in_time = away < braking_way(v.speed) + v.speed * 0.2 + 3;
        std::size_t n = i + 1;
        for (double end = crossing.to; n < ahead.size() && ahead[n].from < end && !has(ahead[n]); ++n) {
            end = std::max(end, ahead[n].to);
        }
        if (stops_first || !in_time || !take_crossings(v, self, std::span(ahead).subspan(i, n - i), time)) {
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
