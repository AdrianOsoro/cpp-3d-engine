#include "engine/physics/walker.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

#include "engine/base/profiler.hpp"

namespace engine {

namespace {

constexpr float kSteepest = std::numbers::pi_v<float> / 2 - 0.001F;  // straight up, "right" would have no direction
constexpr float kEyesFollow = 14;      // a second: how quickly the eyes catch up after an edge, or when crouching
constexpr float kLeastWetToSwim = 0.3F;
constexpr float kClimbOut = 3;         // metres a second, up a bank

// Straight ahead and to the right, on the flat.
Vec3 along(float yaw, float forward, float right) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    return {s * forward + c * right, 0, s * right - c * forward};
}

float towards(float from, float to, float rate, float seconds) { return to + (from - to) * std::exp(-rate * seconds); }

// Whether someone in the water who pushes against a bank would find a place to stand on it.
bool can_climb_out(Ground& ground, const Body& body, Vec3 wish) {
    Span3 box = body.box();
    const Grains up = sweep(ground, box, 1, body.height);
    box.shift(1, up);
    const Grains reach = body.half_width;
    const int axis = std::abs(wish.x) >= std::abs(wish.z) ? 0 : 2;
    const Grains way = (axis == 0 ? wish.x : wish.z) > 0 ? reach : -reach;
    return sweep(ground, box, axis, way) == way;
}

}  // namespace

Vec3 Eye::forward() const {
    const Vec3 flat = along(yaw, 1, 0);
    return {flat.x * std::cos(pitch), std::sin(pitch), flat.z * std::cos(pitch)};
}

Eye Walker::eye() const {
    Place at = place_of(body.at);
    at.y += static_cast<double>(eyes - eyes_behind);
    return {at, yaw, pitch};
}

void turn(Walker& walker, const Wishes& wishes) {
    constexpr float kRound = 2 * std::numbers::pi_v<float>;
    walker.yaw = std::remainder(walker.yaw + wishes.turn_right, kRound);  // kept small, or it would lose its precision
    walker.pitch = std::clamp(walker.pitch + wishes.turn_up, -kSteepest, kSteepest);
}

void step_walker(Ground& ground, Walker& walker, const Wishes& wishes, const Pace& pace, const Nature& nature, float seconds) {
    Body& body = walker.body;
    const bool was_blocked = body.blocked;
    const Surroundings around = look_round(ground, body);
    const bool swims = !wishes.fly && around.under_water > kLeastWetToSwim && !body.on_ground;
    const bool climbs = !wishes.fly && around.at_ladder;

    const bool wants_to_crouch = wishes.crouch && !wishes.fly && !swims && !climbs;
    if (wants_to_crouch) {
        body.height = pace.crouched_height;
        walker.crouching = true;
    } else if (walker.crouching) {
        // Only where there is room to stand up.
        Body tall = body;
        tall.height = pace.height;
        if (is_free(ground, tall.box()) && (!ground.room || ground.room->holds(tall.box()))) {
            body = tall;
            walker.crouching = false;
        }
    }

    const float dry = wishes.fly ? (wishes.run ? pace.fly_fast : pace.fly) : walker.crouching ? pace.crouch : wishes.run ? pace.run : pace.walk;
    const float speed = wishes.fly ? dry : dry + (std::min(pace.swim, dry) - dry) * std::min(around.under_water / nature.floats_at, 1.0F);
    Vec3 wish = along(walker.yaw, wishes.forward, wishes.right);
    const float length = std::sqrt(dot(wish, wish));
    wish = wish * (speed / std::max(length, 1.0F));  // across is not faster than straight, but a stick may ask for less

    Vec3& v = body.velocity;
    const float grip = body.on_ground || wishes.fly || climbs || swims ? pace.grip : pace.grip_in_air;
    v.x = towards(v.x, wish.x, grip, seconds);
    v.z = towards(v.z, wish.z, grip, seconds);
    body.weight = wishes.fly || climbs ? 0.0F : 1.0F;
    body.keeps_to_edges = walker.crouching;
    const float up = (wishes.jump ? 1.0F : 0.0F) - (wishes.crouch ? 1.0F : 0.0F);
    if (wishes.fly) {
        v.y = towards(v.y, up * speed, pace.grip, seconds);
        body.on_ground = false;  // or it would step down stairs in flight
    } else if (climbs) {
        const bool pushes = was_blocked && length > 0;
        v.y = wishes.jump || pushes ? pace.climb : wishes.crouch ? 0 : std::max(v.y - nature.gravity * seconds, -pace.climb);
    } else if (around.under_water > 0 && !body.on_ground && was_blocked && length > 0 && can_climb_out(ground, body, wish)) {
        v.y = std::max(v.y, kClimbOut);  // until the feet have left the water, and the swing carries them over the edge
    } else if (swims) {
        if (up != 0) {
            v.y = towards(v.y, up * pace.swim, pace.grip, seconds);
        }
    } else if (wishes.jump && body.on_ground) {
        // The first step takes its share of gravity at once, so half of it is added for the height to come out right.
        v.y = std::sqrt(2 * nature.gravity * pace.jump_height) + nature.gravity * seconds / 2;
    }
    step_body(ground, body, around, nature, seconds);

    walker.eyes = towards(walker.eyes, walker.crouching ? pace.crouched_eyes : pace.eyes, kEyesFollow, seconds);
    walker.eyes_behind = towards(walker.eyes_behind + static_cast<float>(body.stepped) / static_cast<float>(kGrains), 0, kEyesFollow, seconds);
}

void step_walkers(Jobs& jobs, const CellMap& map, const SolidTable& solids, std::span<Walker> walkers, std::span<const Wishes> wishes, const Pace& pace,
                  const Nature& nature, float seconds) {
    jobs.for_each((walkers.size() + kBodiesInAJob - 1) / kBodiesInAJob, [&](std::size_t group) {
        Ground ground(map, solids);
        for (std::size_t i = group * kBodiesInAJob; i < std::min((group + 1) * kBodiesInAJob, walkers.size()); ++i) {
            turn(walkers[i], wishes[i]);
            step_walker(ground, walkers[i], wishes[i], pace, nature, seconds);
        }
    });
}

// Not Body::around: it only saves time.
void put(ByteWriter& out, const Walker& walker) {
    const Body& body = walker.body;
    for (const auto part : body.at) {
        out.number(static_cast<std::uint64_t>(part));
    }
    for (const float part : {body.velocity.x, body.velocity.y, body.velocity.z, body.weight, walker.yaw, walker.pitch, walker.eyes, walker.eyes_behind}) {
        out.number(std::bit_cast<std::uint32_t>(part));
    }
    for (const std::int32_t part : {body.half_width, body.height, body.step, body.stepped}) {
        out.signed_number(part);
    }
    for (const bool part : {body.on_ground, body.blocked, body.in_a_wall, body.steered, body.keeps_to_edges, walker.crouching}) {
        out.number(static_cast<std::uint8_t>(part));
    }
}

Player::Player(Place feet, const Pace& pace, const Nature& nature) : pace_(pace), nature_(nature) {
    walker_.body.height = pace.height;
    walker_.eyes = pace.eyes;
    put(feet);
}

void Player::put(Place feet) {
    walker_.body.at = spot_of(feet);
    walker_.body.velocity = {};
    walker_.body.on_ground = false;
    walker_.eyes_behind = 0;
    before_ = now_ = walker_.eye().at;
}

void Player::hear(const Wishes& wishes) {
    turn(walker_, wishes);
    waiting_.jump = waiting_.jump || wishes.jump;
    waiting_.strike = waiting_.strike || wishes.strike;
    waiting_.use = waiting_.use || wishes.use;
    waiting_.pick = waiting_.pick || wishes.pick;
    waiting_.slot = wishes.slot >= 0 ? wishes.slot : waiting_.slot;
    waiting_.scroll += wishes.scroll;
}

Wishes Player::next_wishes(const Wishes& wishes) {
    Wishes now = wishes;
    now.turn_right = now.turn_up = 0;  // done already
    now.jump = now.jump || waiting_.jump;
    now.strike = now.strike || waiting_.strike;
    now.use = now.use || waiting_.use;
    now.pick = now.pick || waiting_.pick;
    now.slot = waiting_.slot;
    now.scroll = waiting_.scroll;
    waiting_ = {};
    return now;
}

void Player::step(const CellMap& map, const SolidTable& solids, const std::optional<Span3>& room, const Wishes& wishes) {
    const Timed timed("step");
    Ground ground(map, solids);
    ground.room = room;
    step_walker(ground, walker_, wishes, pace_, nature_, static_cast<float>(steps_.step()));
    before_ = now_;
    now_ = walker_.eye().at;
}

void Player::frame(const CellMap& map, const SolidTable& solids, double seconds, const Wishes& wishes) {
    hear(wishes);
    for (int left = steps_.add(seconds); left > 0; --left) {
        step(map, solids, {}, next_wishes(wishes));
    }
}

Eye Player::eye() const {
    const double share = steps_.share();
    const auto between = [&](double a, double b) { return a + (b - a) * share; };
    return {{between(before_.x, now_.x), between(before_.y, now_.y), between(before_.z, now_.z)}, walker_.yaw, walker_.pitch};
}

}  // namespace engine
