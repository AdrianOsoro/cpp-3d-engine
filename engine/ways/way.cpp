#include "engine/ways/way.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "engine/base/shortcuts.hpp"

namespace engine {

namespace {

constexpr double kFarthestStraight = 16;  // metres: further than that nobody sees that a way has a corner too many
constexpr double kNear = 0.15;            // metres from a point: it is reached
constexpr float kTurn = 0.2F;             // radians in a step

// The steps go from cell to cell, but nobody walks like that: leaves out each point that one can walk past in a straight line.
void straighten(CellSteps& steps, std::vector<WayPoint>& points) {
    std::vector<std::size_t> other_steps{0};  // jumps and falls up to each point: past those there is no straight line
    for (std::size_t i = 1; i < points.size(); ++i) {
        other_steps.push_back(other_steps.back() + (points[i].how == StepKind::walk ? 0 : 1));
    }
    std::vector<WayPoint> kept;
    // With room to spare and without: someone wider may lie on what someone narrow falls past.
    const auto can = [&](std::size_t from, std::size_t to) {
        const Place &a = points[from].at, &b = points[to].at;
        return other_steps[from] == other_steps[to] && std::hypot(b.x - a.x, b.z - a.z) < kFarthestStraight && steps.straight(a, b, grains_of(kNear)) && steps.straight(a, b);
    };
    for (const std::size_t stays : corners_that_stay(points.size(), can)) {
        kept.push_back(points[stays]);
    }
    points = std::move(kept);
}

}  // namespace

// So far it is at least, if nothing is in the way: straight across the squares, then along them.
float WayFinder::guess(const Standing& at) const {
    const auto x = static_cast<float>(std::abs(at.x - to_.x)), z = static_cast<float>(std::abs(at.z - to_.z));
    return std::max(x, z) + (std::numbers::sqrt2_v<float> - 1) * std::min(x, z);
}

bool WayFinder::begin(Ground& ground, const Legs& legs, Place from, Place to) {
    legs_ = legs;
    arrived_ = false;
    CellSteps steps(ground, legs_);
    const std::optional<Standing> start = steps.standing(from), end = steps.standing(to);
    if (!start) {
        return false;
    }
    can_end_ = end.has_value();
    const Spot spot = spot_of(to);
    to_ = end.value_or(Standing{static_cast<std::int32_t>(spot[0] >> kGrainBits), static_cast<std::int32_t>(spot[2] >> kGrainBits), static_cast<std::int32_t>(spot[1])});
    search_.begin(*start, guess(*start));
    return true;
}

SearchEnd WayFinder::go_on(Ground& ground, std::size_t places) {
    CellSteps steps(ground, legs_);
    const SearchEnd end = search_.go_on(
        places,
        [&](const Standing& at, auto&& step) {
            for (const CellSteps::Step& one : steps.from(at)) {
                step(one.to, one.costs, static_cast<std::uint8_t>(one.how));
            }
        },
        [&](const Standing& at) { return guess(at); }, [&](const Standing& at) { return can_end_ && at == to_; });
    arrived_ = end == SearchEnd::there;
    return end;
}

Way WayFinder::way(Ground& ground) const {
    std::vector<Cells::Leg> legs;
    search_.way(legs);
    Way way{.points = {}, .arrives = arrived_, .costs = legs.empty() ? 0 : legs.back().costs};
    way.points.reserve(legs.size());
    for (const Cells::Leg& leg : legs) {
        way.points.push_back({place_of(leg.to), static_cast<StepKind>(leg.how)});
    }
    CellSteps steps(ground, legs_);
    straighten(steps, way.points);
    return way;
}

Way find_way(Ground& ground, const Legs& legs, Place from, Place to, std::size_t most_places) {
    WayFinder finder;
    if (!finder.begin(ground, legs, from, to)) {
        return {};
    }
    finder.go_on(ground, most_places);
    return finder.way(ground);
}

bool holds(Ground& ground, const Legs& legs, const Way& way, std::size_t point) {
    CellSteps steps(ground, legs);
    const WayPoint &from = way.points[point - 1], &to = way.points[point];
    if (to.how == StepKind::walk && steps.straight(from.at, to.at)) {
        return true;
    }
    // Otherwise it is a single step: through water a way is never straightened.
    const std::optional<Standing> here = steps.standing(from.at), there = steps.standing(to.at);
    return here && there && std::ranges::any_of(steps.from(*here), [&](const CellSteps::Step& step) { return step.to == *there && step.how == to.how; });
}

std::size_t good_from(Ground& ground, const Legs& legs, const Way& way, std::size_t next) {
    std::size_t i = std::max<std::size_t>(next, 1);
    while (i < way.points.size() && holds(ground, legs, way, i)) {
        ++i;
    }
    return std::min(i, way.points.size());
}

Wishes wishes_along(const Way& way, OnTheWay& on, const Walker& walker) {
    const Place at = place_of(walker.body.at);
    while (!on.done(way)) {
        const WayPoint& to = way.points[on.next];
        const double x = to.at.x - at.x, z = to.at.z - at.z, far = std::hypot(x, z);
        // After a jump or a fall it is there only when it stands, and at the right height: under a bridge is not on it.
        const bool arrived = far < kNear && std::abs(to.at.y - at.y) < 1 && (to.how == StepKind::walk || walker.body.on_ground);
        if (arrived) {
            ++on.next, on.nearest = 1e9F, on.no_nearer = 0;
            continue;
        }
        const auto left = static_cast<float>(far + std::abs(to.at.y - at.y));
        ++on.no_nearer;
        if (left < on.nearest - 0.02F) {
            on.nearest = left, on.no_nearer = 0;
        }
        const float wanted = far < 1e-6 ? walker.yaw : static_cast<float>(std::atan2(x, -z));  // 0 looks north, which is -z
        const float turn = std::remainder(wanted - walker.yaw, 2 * std::numbers::pi_v<float>);
        // Whoever has to turn far does not run ahead meanwhile, and the end is not overshot.
        const bool last = on.next + 1 == way.points.size();
        const float forward = std::max(0.0F, std::cos(turn)) * (last ? std::clamp(static_cast<float>(far) * 2, 0.3F, 1.0F) : 1);
        // Not again as soon as it has landed.
        const bool jump = to.how == StepKind::jump && (far > 0.4 || at.y < to.at.y) && std::abs(turn) < 0.3F;
        return {.forward = forward, .turn_right = std::clamp(turn, -kTurn, kTurn), .jump = jump};
    }
    return {};
}

}  // namespace engine
