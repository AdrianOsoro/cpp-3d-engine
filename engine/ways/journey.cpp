#include "engine/ways/journey.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace engine {

namespace {
constexpr int kMostInVain = 3;           // so often it tries again without getting anywhere
constexpr std::size_t kLooksAhead = 3;   // points
constexpr double kSomewhere = 1.5;       // metres: a way that leads no further than this leads nowhere
}

void Journey::ask(WayRequests& requests, const Walker& walker) {
    end(requests);
    ticket_ = requests.ask(legs_, place_of(walker.body.at), to_);
    ++asked_;
}

void Journey::end(WayRequests& requests) {
    requests.cancel(ticket_);
    ticket_ = {};
}

// One part of the way in each step, and only what comes next: what is far away may change again before anybody gets there.
bool Journey::still_holds(Ground& ground) {
    const std::uint64_t now = ground.cells.revision();
    if (now == revision_) {
        return true;
    }
    if (looked_in_ != now) {
        looked_in_ = now, looked_ = on_.next - 1;
    }
    looked_ = std::max(looked_, on_.next - 1);
    if (looked_ + 1 >= std::min(way_.points.size(), on_.next + kLooksAhead)) {
        return true;
    }
    ++looked_;
    return holds(ground, legs_, way_, looked_);
}

Wishes Journey::step(WayRequests& requests, Ground& ground, const Walker& walker) {
    if (state_ == State::arrived || state_ == State::cannot) {
        return {};
    }
    if (state_ == State::looking) {
        if (std::optional<Way> found = requests.take(ticket_)) {
            ticket_ = {};
            way_ = std::move(*found), on_ = {}, revision_ = ground.cells.revision();
            const auto far = [&] { return std::hypot(way_.points.back().at.x - way_.points.front().at.x, way_.points.back().at.z - way_.points.front().at.z); };
            in_vain_ = way_.arrives || (!way_.points.empty() && far() > kSomewhere) ? in_vain_ : in_vain_ + 1;
            state_ = in_vain_ >= kMostInVain ? State::cannot : State::going;
        } else if (!requests.waits(ticket_) && walker.body.on_ground) {  // nobody can plan from the middle of a jump
            ask(requests, walker);
        }
        return {};
    }
    if (on_.stuck() || !still_holds(ground)) {
        in_vain_ += on_.stuck() ? 1 : 0;
        state_ = in_vain_ >= kMostInVain ? State::cannot : State::looking;
        return {};
    }
    const Wishes wishes = wishes_along(way_, on_, walker);
    if (on_.done(way_)) {
        state_ = way_.arrives ? State::arrived : State::looking;
    }
    return wishes;
}

}  // namespace engine
