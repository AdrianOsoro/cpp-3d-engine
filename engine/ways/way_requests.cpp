#include "engine/ways/way_requests.hpp"

#include <algorithm>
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

void WayRequests::work(Desk& desk, const Asked& asked, Ground& ground, std::size_t places) const {
    if (desk.begun == 0) {
        desk.begun = 1, desk.revision = ground.cells.revision();
        if (!desk.finder.begin(ground, asked.legs, asked.from, asked.to)) {
            desk.found = Way{};
            return;
        }
    }
    const SearchEnd end = desk.finder.go_on(ground, places);
    if (end == SearchEnd::searching && desk.finder.looked_at() < limits_.places_for_one) {
        return;
    }
    Way way = desk.finder.way(ground);
    // What was looked at in earlier steps may have changed since.
    if (desk.revision != ground.cells.revision() && desk.begun < kMostTries && (!way.arrives || good_from(ground, asked.legs, way) < way.points.size())) {
        const int begun = desk.begun + 1;
        desk.revision = ground.cells.revision();
        if (desk.finder.begin(ground, asked.legs, asked.from, asked.to)) {
            desk.begun = begun;
            return;
        }
        way = {};
    }
    desk.found = std::move(way);
}

void WayRequests::step(Jobs& jobs, const CellMap& map, const SolidTable& solids) {
    const Timed timed("ways");
    std::vector<std::pair<Desk*, const Asked*>> work_now;
    busy_ = 0;
    for (Desk& desk : desks_) {
        const Asked* asked = desk.begun == 0 ? nullptr : asked_.find(desk.ticket);
        if (asked == nullptr) {  // free, or cancelled meanwhile
            desk.begun = 0;
            while (asked == nullptr && !row_.empty()) {
                desk.ticket = row_.front();
                row_.pop_front();
                asked = asked_.find(desk.ticket);
            }
        }
        if (asked != nullptr) {
            work_now.push_back({&desk, asked});
        }
    }
    if (work_now.empty()) {
        return;
    }
    const std::size_t each = limits_.places_in_a_step / work_now.size();
    jobs.for_each(work_now.size(), [&](std::size_t i) {
        Ground ground(map, solids);
        work(*work_now[i].first, *work_now[i].second, ground, each);
    });
    for (const auto& [desk, asked] : work_now) {
        if (desk->found) {
            asked_.find(desk->ticket)->found = std::move(desk->found);
            desk->found.reset();
            desk->begun = 0;
        } else {
            ++busy_;
        }
    }
}

}  // namespace engine
