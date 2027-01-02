#include "engine/rigid/people/way_map.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "engine/base/shortcuts.hpp"
#include "engine/base/trig.hpp"

namespace engine::rigid {

namespace {

constexpr float kSpare = 0.005f;          // metres for a walker of size 1: wider than the walker, which keeps Walker::kApart from everything itself
constexpr float kDeepest = 0.05f;         // metres in something: it still stands on it or beside it, and not inside
constexpr float kFarthestStraight = 16;   // metres: further than that nobody sees that a way has a corner too many
constexpr float kLevel = 0.98f;           // the upward part of a surface's direction: with more than this a ball surely lies on it, and on no edge
constexpr float kNear = 0.15f;            // metres from a point: it is reached

float flat(Vec3 v) { return trig::hypot(v.x, v.z); }

}  // namespace

std::size_t WayMap::KeyHash::operator()(const Key& key) const {
    std::uint64_t all = 0;
    for (const std::int32_t part : {key.x, key.z, key.high}) {
        all = (all ^ static_cast<std::uint32_t>(part)) * 0x9e3779b97f4a7c15U;
        all ^= all >> 29;
    }
    return all;
}

// Puts the lowest ball of the body down on what is below. `low`: the middle of that ball. Nothing: too deep, or too steep to stand on.
std::optional<Place> WayMap::settle(const World& world, Place low, float deepest) const {
    const float radius = rules_.walker.radius + kSpare * rules_.walker.size();
    const std::optional<Met> ground = world.first_on(low, {0, -deepest, 0}, radius, rules_.asking);
    if (!ground) {
        return std::nullopt;
    }
    const float level = trig::cos(rules_.walker.steepest);
    if (ground->out.y < kLevel) {
        // On the edge of a step a ball touches aslant, although the step is level. A line sees what is really below the middle; and from there the edge
        // must be no higher than a step, or one would creep up the side of a wall bit by bit.
        const std::optional<Met> below = world.first_on(low, {0, -deepest - radius, 0}, 0, rules_.asking);
        if (!below || below->out.y < level || ground->at.y - below->at.y > static_cast<double>(rules_.walker.step)) {
            return std::nullopt;
        }
    }
    return low + Vec3{0, -deepest * ground->part - radius, 0};
}

// A short way on, no longer than half a metre, so that steep ground does not rise by more than a step.
std::optional<Place> WayMap::part(const World& world, Place from, Vec3 way, float deepest) const {
    const WalkerRules& walker = rules_.walker;
    const float radius = walker.radius + kSpare * walker.size();
    const float low = walker.step + radius, high = std::max(walker.height - radius, low);
    const int balls = static_cast<int>(std::ceil((high - low) / radius)) + 1;
    for (int i = 0; i < balls; ++i) {
        const float up = balls == 1 ? low : low + (high - low) * static_cast<float>(i) / static_cast<float>(balls - 1);
        if (world.first_on(from + Vec3{0, up, 0}, way, radius, rules_.asking)) {
            return std::nullopt;
        }
    }
    const std::optional<Place> feet = settle(world, from + way + Vec3{0, low, 0}, walker.step + deepest);
    if (!feet) {
        return std::nullopt;
    }
    const auto rise = static_cast<float>(feet->y - from.y);
    if (rise > 0 && world.first_on(from + way + Vec3{0, high, 0}, {0, rise, 0}, radius, rules_.asking)) {
        return std::nullopt;  // it would knock its head
    }
    return feet;
}

std::optional<Place> WayMap::walk(const World& world, Place from, Place to) const {
    const Vec3 all{static_cast<float>(to.x - from.x), 0, static_cast<float>(to.z - from.z)};
    const int parts = std::max(1, static_cast<int>(std::ceil(flat(all) / std::min(0.3f, rules_.walker.radius))));
    std::optional<Place> at = from;
    for (int i = 0; i < parts && at; ++i) {
        at = part(world, *at, all * (1 / static_cast<float>(parts)), rules_.walker.step);
    }
    return at;
}

// A sweep does not see what it begins in, so whoever begins inside a thing would walk out through its side.
bool WayMap::has_room(const World& world, Place feet) const {
    const WalkerRules& walker = rules_.walker;
    std::vector<Meeting> near;
    const Solid body{.shape = Shape::capsule, .half = {walker.radius, std::max(walker.height / 2 - walker.radius, 0.0f), 0}};
    world.meet(body, {feet + Vec3{0, walker.height / 2, 0}, {}}, 0, near, rules_.asking);
    return std::ranges::none_of(near, [&](const Meeting& meeting) { return meeting.gap < -kDeepest * walker.size(); });
}

// Nobody keeps to a line exactly, so it has to hold a little to the left and to the right of it as well.
bool WayMap::straight(const World& world, Place from, Place to) const {
    const Vec3 way{static_cast<float>(to.x - from.x), 0, static_cast<float>(to.z - from.z)};
    const float far = flat(way);
    const Vec3 aside = far > 0 ? Vec3{way.z, 0, -way.x} * (kNear * rules_.walker.size() / far) : Vec3{};
    for (const float side : {0.0f, 1.0f, -1.0f}) {
        const std::optional<Place> feet = walk(world, from + aside * side, to + aside * side);
        if (!feet || std::abs(feet->y - to.y) > static_cast<double>(rules_.walker.step)) {
            return false;
        }
    }
    return true;
}

std::uint32_t WayMap::spot(Key key, Place at) {
    const auto [entry, is_new] = index_.try_emplace(key, static_cast<std::uint32_t>(spots_.size()));
    if (is_new) {
        spots_.push_back({.key = key, .at = at, .steps = {}});
    }
    return entry->second;
}

void WayMap::try_steps(const World& world, std::uint32_t from) {
    const Key key = spots_[from].key;
    const Place at = spots_[from].at;
    std::array<Step, 8> steps;
    std::uint8_t count = 0;
    for (const auto& [x, z] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}}) {
        const Place to{static_cast<double>(key.x + x) * static_cast<double>(rules_.net), at.y, static_cast<double>(key.z + z) * static_cast<double>(rules_.net)};
        const float far = x != 0 && z != 0 ? rules_.net * std::numbers::sqrt2_v<float> : rules_.net;
        float falls = 0;
        std::optional<Place> feet = walk(world, at, to);
        if (!feet && rules_.farthest_fall > 0) {
            feet = part(world, at, to - at, rules_.farthest_fall);
            falls = feet ? std::max(0.0f, static_cast<float>(at.y - feet->y)) : 0;
        }
        if (feet) {
            const std::uint32_t there = spot({key.x + x, key.z + z, static_cast<std::int32_t>(std::lround(feet->y * 100))}, *feet);
            steps[count++] = {there, far + falls * rules_.fall_costs};
        }
    }
    Spot& done = spots_[from];
    done.steps = steps, done.count = count, done.tried = true;
}

// The point of the net from which to begin: the nearest to which one can walk.
std::optional<std::uint32_t> WayMap::enter(const World& world, Place from) {
    const auto net = static_cast<double>(rules_.net);
    const auto x = static_cast<std::int32_t>(std::floor(from.x / net)), z = static_cast<std::int32_t>(std::floor(from.z / net));
    std::optional<std::uint32_t> best;
    float nearest = 1e9f;
    for (std::int32_t dz = -1; dz <= 2; ++dz) {
        for (std::int32_t dx = -1; dx <= 2; ++dx) {
            const Place to{(x + dx) * net, from.y, (z + dz) * net};
            const float far = flat(to - from);
            if (far >= nearest) {
                continue;
            }
            if (const std::optional<Place> feet = walk(world, from, to)) {
                nearest = far;
                best = spot({x + dx, z + dz, static_cast<std::int32_t>(std::lround(feet->y * 100))}, *feet);
            }
        }
    }
    return best;
}

float WayMap::guess(std::uint32_t at) const {
    // Not quite all of what is left: the end lies between the points of the net.
    const Vec3 left = to_ - spots_[at].at;
    const float x = std::abs(left.x), z = std::abs(left.z);
    return std::max(0.0f, std::max(x, z) + (std::numbers::sqrt2_v<float> - 1) * std::min(x, z) - rules_.net);
}

bool WayMap::begin(const World& world, Place from, Place to) {
    arrived_ = false;
    const std::optional<Place> stands = settle(world, from + Vec3{0, rules_.walker.step + rules_.walker.radius + kSpare * rules_.walker.size(), 0}, 2 * rules_.walker.step);
    const std::optional<std::uint32_t> start = stands && has_room(world, *stands) ? enter(world, *stands) : std::nullopt;
    if (!start) {
        return false;
    }
    from_ = *stands, to_ = to;
    search_.begin(*start, guess(*start));
    return true;
}

SearchEnd WayMap::go_on(const World& world, std::size_t places) {
    const std::size_t tried = tried_, known = search_.looked_at();
    SearchEnd end = SearchEnd::searching;
    while (end == SearchEnd::searching) {
        const std::size_t is_new = tried_ - tried, was_known = search_.looked_at() - known - is_new;
        if (is_new + was_known / kKnown >= places) {
            break;
        }
        end = look_at_one(world);
    }
    arrived_ = end == SearchEnd::there;
    return end;
}

SearchEnd WayMap::look_at_one(const World& world) {
    return search_.go_on(
        1,
        [&](std::uint32_t at, auto&& step) {
            if (!spots_[at].tried) {
                try_steps(world, at);
                ++tried_;
            }
            const Spot& spot = spots_[at];
            for (std::size_t i = 0; i < spot.count; ++i) {
                step(spot.steps[i].to, spot.steps[i].costs, 0);
            }
        },
        [&](std::uint32_t at) { return guess(at); },
        [&](std::uint32_t at) {
            const Vec3 left = to_ - spots_[at].at;
            if (flat(left) > rules_.net || std::abs(left.y) > 2 * rules_.walker.step) {
                return false;
            }
            const std::optional<Place> feet = walk(world, spots_[at].at, to_);
            return feet && std::abs(feet->y - to_.y) < static_cast<double>(rules_.walker.step);
        });
}

Way WayMap::way(const World& world) const {
    std::vector<Search<std::uint32_t, IndexHash>::Leg> legs;
    search_.way(legs);
    std::vector<Place> all{from_};
    for (const auto& leg : legs) {
        all.push_back(spots_[leg.to].at);
    }
    if (arrived_) {
        all.push_back(to_);
    }
    // Nobody walks from point to point of a net: leaves out each that one can walk past in a straight line.
    Way way{.points = {}, .arrives = arrived_, .costs = legs.empty() ? 0 : legs.back().costs};
    const auto can = [&](std::size_t from, std::size_t to) { return flat(all[to] - all[from]) < kFarthestStraight && straight(world, all[from], all[to]); };
    for (const std::size_t stays : corners_that_stay(all.size(), can)) {
        way.points.push_back(all[stays]);
    }
    return way;
}

Way WayMap::find(const World& world, Place from, Place to, std::size_t most_places) {
    if (!begin(world, from, to)) {
        return {};
    }
    go_on(world, most_places);
    return way(world);
}

void WayMap::forget(Place middle, float reach) {
    const float all = reach + 2 * rules_.net + rules_.walker.radius;
    for (Spot& spot : spots_) {
        spot.tried = spot.tried && flat(spot.at - middle) > all;
    }
}

WalkerWish wish_along(const Way& way, OnTheWay& on, const Walker& walker, float pace, float seconds) {
    const Place at = walker.feet();
    while (!on.done(way)) {
        const Vec3 left = way.points[on.next] - at;
        const float far = flat(left);
        if (far < kNear && std::abs(left.y) < 0.6f && walker.on_ground()) {
            ++on.next, on.nearest = 1e9f, on.in_vain = 0;
            continue;
        }
        const float rest = far + std::abs(left.y);
        on.in_vain += seconds;
        if (rest < on.nearest - 0.02f) {
            on.nearest = rest, on.in_vain = 0;
        }
        const bool last = on.next + 1 == way.points.size();
        const float speed = last ? std::min(pace, std::max(far * 4, 0.3f)) : pace;
        return {.velocity = far < 1e-5f ? Vec3{} : Vec3{left.x, 0, left.z} * (speed / far)};
    }
    return {};
}

}  // namespace engine::rigid
