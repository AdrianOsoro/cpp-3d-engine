#include "engine/ways/way_requests.hpp"

#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <utility>

#include "engine/base/profiler.hpp"

namespace engine {

namespace {
constexpr int kMostTries = 3;  // where the land changes all the time, a way that no longer holds is better than none: whoever walks it looks again
}

WayRequests::WayRequests(const WayLimits& limits) : limits_(limits), desks_(limits.at_once) {
    if (limits.at_once == 0 || limits.places_in_a_step < limits.at_once) {
        throw std::invalid_argument("each search needs a place to look at in every step");
    }
}

WayTicket WayRequests::ask(const Legs& legs, Place from, Place to) {
    const WayTicket ticket = asked_.add({legs, from, to, std::nullopt});
    row_.push_back(ticket);
    return ticket;
}

std::optional<Way> WayRequests::take(WayTicket ticket) {
    Asked* const asked = asked_.find(ticket);
    if (asked == nullptr || !asked->found) {
        return std::nullopt;
    }
    std::optional<Way> way = std::move(asked->found);
    asked_.remove(ticket);
    return way;
}

// A search for all of a short way; or for a long one, over the cubes.
void WayRequests::begin(Desk& desk, const Asked& asked, Ground& ground, std::size_t map) const {
    desk.begun = 1, desk.revision = ground.cells.revision();
    desk.map.reset(), desk.beyond.reset();
    CellSteps steps(ground, asked.legs);
    const std::optional<Standing> start = steps.standing(asked.from);
    if (!start) {
        desk.found = Way{};
        return;
    }
    const std::optional<Standing> end = steps.standing(asked.to);
    const Standing to = end.value_or(cell_of(asked.to));
    if (least_between(*start, to) >= limits_.far) {
        desk.map = map;
        desk.far.begin(*start, to, end.has_value());
    } else {
        desk.finder.begin(ground, asked.legs, asked.from, asked.to);
    }
}

// The way over the cubes is there: which part of it is worked out cell by cell.
void WayRequests::choose_part(Desk& desk, const Asked& asked, Ground& ground) const {
    desk.map.reset();
    const std::vector<FarFinder::Leg> legs = desk.far.way();
    const bool there = desk.far.state() == FarFinder::State::there;
    const auto part = std::ranges::find_if(legs, [&](const FarFinder::Leg& leg) { return leg.costs >= limits_.worked_out; });
    if (part == legs.end() || (there && part + 1 == legs.end())) {  // the end is near; or, if there is no way, the place from which one gets no nearer
        desk.finder.begin(ground, asked.legs, asked.from, asked.to);
        return;
    }
    desk.beyond = legs.back().costs - part->costs;
    desk.finder.begin(ground, asked.legs, asked.from, place_of(part->to));
}

void WayRequests::work(Desk& desk, const Asked& asked, Ground& ground, std::size_t places) const {
    const SearchEnd end = desk.finder.go_on(ground, places);
    if (end == SearchEnd::searching && desk.finder.looked_at() < limits_.places_for_one) {
        return;
    }
    Way way = desk.finder.way(ground);
    // What was looked at in earlier steps may have changed since.
    if (desk.revision != ground.cells.revision() && desk.begun < kMostTries && (!way.arrives || good_from(ground, asked.legs, way) < way.points.size())) {
        const int begun = desk.begun + 1;
        desk.revision = ground.cells.revision(), desk.beyond.reset();
        if (desk.finder.begin(ground, asked.legs, asked.from, asked.to)) {
            desk.begun = begun;
            return;
        }
        way = {};
    }
    if (desk.beyond && way.arrives) {  // at the end of this part only
        way.arrives = false, way.goes_on = desk.beyond;
    }
    desk.found = std::move(way);
}

std::size_t WayRequests::map_for(const Legs& legs) {
    const auto mine = std::ranges::find(maps_, legs, &FarMap::legs);
    if (mine == maps_.end()) {
        maps_.emplace_back(legs);
        return maps_.size() - 1;
    }
    return static_cast<std::size_t>(mine - maps_.begin());
}

// All long searches, in rounds: each goes on until it needs a cube that nobody knows yet, then these are learned, and so on. Nobody reads a map while it
// changes, so no lock is needed, and it does not matter which thread is the quicker one.
void WayRequests::go_far(Jobs& jobs, const CellMap& map, const SolidTable& solids, std::size_t places) {
    std::vector<Desk*> on;
    for (Desk& desk : desks_) {
        if (desk.begun > 0 && desk.map) {
            on.push_back(&desk);
        }
    }
    std::vector<std::size_t> looked_at;
    std::vector<FarMap::Wish> wishes;
    while (!on.empty() && places > 0) {
        const std::size_t each = std::max<std::size_t>(places / on.size(), 1);
        looked_at.assign(on.size(), 0);
        jobs.for_each(on.size(), [&](std::size_t i) { looked_at[i] = on[i]->far.go_on(maps_[*on[i]->map], each); });
        std::size_t spent = std::accumulate(looked_at.begin(), looked_at.end(), std::size_t{0});
        for (std::size_t which = 0; which < maps_.size(); ++which) {
            wishes.clear();
            for (const Desk* const desk : on) {
                if (desk->map == which && desk->far.state() == FarFinder::State::waits && desk->far.looked_at() < limits_.cubes_for_one) {
                    wishes.push_back(desk->far.wish());
                }
            }
            if (!wishes.empty() && spent < places) {
                spent += maps_[which].learn(jobs, map, solids, wishes, places - spent);
            }
        }
        places -= std::min(places, std::max<std::size_t>(spent, 1));
        std::erase_if(on, [&](Desk* desk) {
            const FarFinder::State state = desk->far.state();
            const bool over = state == FarFinder::State::there || state == FarFinder::State::nowhere || desk->far.looked_at() >= limits_.cubes_for_one;
            if (over) {
                Ground ground(map, solids);
                choose_part(*desk, *asked_.find(desk->ticket), ground);
            }
            return over;
        });
    }
}

void WayRequests::step(Jobs& jobs, const CellMap& map, const SolidTable& solids) {
    const Timed timed("ways");
    for (FarMap& far : maps_) {
        far.keep_up(map);
    }
    busy_ = 0;
    Ground ground(map, solids);
    for (Desk& desk : desks_) {
        const Asked* asked = desk.begun == 0 ? nullptr : asked_.find(desk.ticket);
        if (asked != nullptr) {
            continue;
        }
        desk.begun = 0;  // free, or cancelled meanwhile
        while (asked == nullptr && !row_.empty()) {
            desk.ticket = row_.front();
            row_.pop_front();
            asked = asked_.find(desk.ticket);
        }
        if (asked != nullptr) {
            begin(desk, *asked, ground, map_for(asked->legs));
        }
    }
    const auto busy = static_cast<std::size_t>(std::ranges::count_if(desks_, [](const Desk& desk) { return desk.begun > 0; }));
    if (busy == 0) {
        return;
    }
    const std::size_t each = limits_.places_in_a_step / busy;
    go_far(jobs, map, solids, each * static_cast<std::size_t>(std::ranges::count_if(desks_, [](const Desk& desk) { return desk.begun > 0 && desk.map; })));
    std::vector<Desk*> near;
    for (Desk& desk : desks_) {
        if (desk.begun > 0 && !desk.map && !desk.found) {
            near.push_back(&desk);
        }
    }
    jobs.for_each(near.size(), [&](std::size_t i) {
        Ground mine(map, solids);
        work(*near[i], *asked_.find(near[i]->ticket), mine, each);
    });
    for (Desk& desk : desks_) {
        if (desk.begun > 0 && desk.found) {
            asked_.find(desk.ticket)->found = std::move(desk.found);
            desk.found.reset();
            desk.begun = 0;
        } else if (desk.begun > 0) {
            ++busy_;
        }
    }
}

}  // namespace engine
