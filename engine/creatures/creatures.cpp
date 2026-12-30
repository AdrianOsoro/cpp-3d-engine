#include "engine/creatures/creatures.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <numbers>
#include <span>

#include "engine/base/bytes.hpp"
#include "engine/base/profiler.hpp"
#include "engine/physics/ray.hpp"

namespace engine {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTurn = 0.12F;           // radians in a step
constexpr std::size_t kInAJob = 128;     // each one is about a microsecond of work
constexpr std::uint64_t kArrangeEvery = 256;  // steps; in that time nobody gets far from the old neighbours
constexpr double kHighest = 24;          // metres above or below the player: neither on towers nor in shafts

std::uint32_t throw_dice(std::uint32_t& state, std::uint32_t below) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state % below;
}

// Section after section, and within one the squares of eight metres.
std::uint64_t neighbourhood(const Walker& walker) {
    const auto along = [&](std::size_t axis, int metres) { return static_cast<std::uint64_t>((walker.body.at[axis] >> kGrainBits >> metres) + (1 << 23)) & 0xffffff; };
    return along(2, 5) << 34 | along(0, 5) << 10 | (along(2, 3) & 3) << 2 | (along(0, 3) & 3);
}

Pose pose_of(const Walker& walker) { return posed(place_of(walker.body.at), walker.yaw); }

}  // namespace

Wishes wishes_of(Head& head, const Walker& walker) {
    if (head.turning == 0) {
        const bool stuck = walker.body.blocked;
        if (stuck || throw_dice(head.dice, 240) == 0) {
            const float angle = 0.3F + static_cast<float>(throw_dice(head.dice, 100)) * 0.012F;
            head.turning = throw_dice(head.dice, 2) == 0 ? angle : -angle;
        }
    }
    const float now = std::clamp(head.turning, -kTurn, kTurn);
    head.turning -= now;
    // Up, for whoever is in the water. On land a step is jumped only if it is in the way.
    const bool jump = !walker.body.on_ground || (walker.body.blocked && throw_dice(head.dice, 8) == 0);
    return {.forward = 1, .turn_right = now, .jump = jump};
}

Thing Creatures::make(Place feet, float yaw, std::uint32_t seed) {
    Walker walker;
    walker.body.at = spot_of(feet);
    walker.body.height = rules_.pace.height;
    walker.eyes = rules_.pace.eyes;
    walker.yaw = yaw;
    const Pose pose = pose_of(walker);
    looked_ = false;
    return things_.make(pose, Before{pose, {}}, walker, Head{.dice = seed == 0 ? 1 : seed});
}

void Creatures::remove(Thing creature) {
    looked_ = false;
    things_.remove(creature);
}

bool Creatures::put(Thing creature, Place feet) {
    Walker* const walker = things_.get<Walker>(creature);
    if (walker == nullptr) {
        return false;
    }
    walker->body.at = spot_of(feet);
    walker->body.velocity = {};
    walker->body.on_ground = false;
    walker->eyes_behind = 0;
    const Pose pose = pose_of(*walker);
    things_.set(creature, pose);
    things_.set(creature, Before{pose, {}});
    looked_ = false;
    return true;
}

std::optional<Thing> Creatures::settle(const CellMap& map, const SolidTable& solids, const Body& player, double nearest, double farthest) {
    const Place middle = place_of(player.at);
    const double angle = throw_dice(dice_, 6283) / 1000.0, away = nearest + (farthest - nearest) * throw_dice(dice_, 1000) / 1000.0;
    const Place from{middle.x + std::sin(angle) * away, middle.y + kHighest, middle.z + std::cos(angle) * away};
    Ground ground(map, solids);
    const std::optional<Seen> below = look_along(ground, from, {0, -1, 0}, 2 * kHighest, true);
    if (!below || below->id == kUnknown || !solids.stops(below->id)) {
        return std::nullopt;
    }
    Body body;
    body.at = spot_of({from.x, below->at.y, from.z});
    body.height = rules_.pace.height;
    look();
    // If the line began inside a hill or a house, there is no room for a body here.
    if (!is_free(ground, body.box()) || !crowd_.is_free(body.box())) {
        return std::nullopt;
    }
    return make(place_of(body.at), static_cast<float>(throw_dice(dice_, 6283)) / 1000 - kPi, dice_);
}

void Creatures::look() {
    if (!looked_) {
        crowd_.look(things_, jobs_, kStep);
        looked_ = true;
    }
}

Span3 Creatures::room(const Body& body) {
    look();
    return crowd_.room(body, kStep);
}

void Creatures::near(const Body& body, double metres, std::vector<Body>& out) {
    look();
    out.clear();
    crowd_.each_near(body, grains_of(metres), [&](Thing thing, const Span3&) { out.push_back(things_.get<Walker>(thing)->body); });
}

std::uint64_t Creatures::fingerprint() {
    ByteWriter all;
    all.number(steps_);
    all.number(dice_);
    things_.each<const Head, const Walker>([&](const Head& head, const Walker& walker) {
        all.number(head.dice);
        all.number(std::bit_cast<std::uint32_t>(head.turning));
        engine::put(all, walker);
    });
    return checksum(all.view());
}

void Creatures::step(const CellMap& map, const SolidTable& solids, const Body& player) {
    const Timed timed("creatures");
    if (steps_++ % kArrangeEvery == 0) {
        things_.arrange<Walker>(jobs_, neighbourhood);
    }
    look();
    const Place middle = place_of(player.at);
    const auto is_far = [&](const Pose& pose) { return std::hypot(pose.at.x - middle.x, pose.at.y - middle.y, pose.at.z - middle.z) > rules_.farthest; };
    std::atomic<bool> some_are_far = false;
    // All that each one does in a step in one loop: the threads meet once, not once for every little thing.
    things_.each_block<Head, Walker, Pose, Before>(jobs_, [&](std::size_t, std::span<const Thing> who, std::span<Head> heads, std::span<Walker> walkers, std::span<Pose> poses, std::span<Before> before) {
        Ground ground(map, solids);
        bool far = false;
        for (std::size_t i = 0; i < who.size(); ++i) {
            Walker& walker = walkers[i];
            before[i].pose = poses[i];
            const Elbow elbow = crowd_.elbow(walker.body, who[i], &player, kStep);
            ground.room = elbow.room;
            if (elbow.push != 0) {
                const Grains most = grains_of(static_cast<double>(rules_.nature.way_out * kStep));
                const auto axis = static_cast<std::size_t>(elbow.axis);
                walker.body.at[axis] += sweep(ground, walker.body.box(), elbow.axis, elbow.push > 0 ? std::min(most, elbow.room.high[axis] - walker.body.box().high[axis]) : -std::min(most, walker.body.box().low[axis] - elbow.room.low[axis]));
            }
            const Wishes wishes = wishes_of(heads[i], walker);
            turn(walker, wishes);
            step_walker(ground, walker, wishes, rules_.pace, rules_.nature, kStep);
            poses[i] = pose_of(walker);
            far = far || is_far(poses[i]);
        }
        if (far) {
            some_are_far = true;
        }
    }, kInAJob);
    if (some_are_far) {
        things_.each<const Head, const Pose>([&](Later& later, Thing creature, const Head&, const Pose& pose) {
            if (is_far(pose)) {
                later.remove(creature);
            }
        });
    }
    looked_ = false;
    look();
}

}  // namespace engine
