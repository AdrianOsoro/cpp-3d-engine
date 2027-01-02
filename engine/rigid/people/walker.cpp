#include "engine/rigid/people/walker.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "engine/base/trig.hpp"
#include "engine/rigid/effects/pool.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr float kNothing = 1e-6f;
constexpr float kAtLadder = 0.25f;    // metres from its skin to a ladder: so near it can take hold
constexpr float kFromLadder = 0.05f;  // and so far it keeps while it climbs
constexpr float kOverTop = 0.05f;     // metres: so high above the end of a ladder it is carried over the edge
constexpr float kSettles = 10;        // a second: how quickly it comes to where it wants to be on a ladder
constexpr float kLeapsOff = 2.5f;     // metres a second, away from the ladder
constexpr float kAfloat = 0.3f;       // the share of its height that has to be under water before it swims
constexpr float kWaterStills = 3;     // a second: how quickly water takes the speed of what does not swim against it
constexpr float kClimbsOut = 3;       // metres a second, up a bank
constexpr float kBank = 0.4f;         // metres above the water: as high as that speed carries it

Vec3 on_flat(Vec3 v) { return {v.x, 0, v.z}; }
float share_of(float grip, float seconds) { return 1 - trig::exp(-grip * seconds); }
Solid upright(float radius, float height) { return {.shape = Shape::capsule, .half = {radius, std::max(0.0f, height / 2 - radius), 0}}; }

}  // namespace

Walker::Walker(Place feet, WalkerRules rules)
    : rules_(rules), solid_(upright(rules.radius, rules.height)), height_(rules.height), level_(trig::cos(rules.steepest)), where_{feet + Vec3{0, rules.height / 2 + kApart * rules.size(), 0}, {}} {}

Place Walker::feet() const { return where_.at + Vec3{0, -(height_ / 2 + kApart * rules_.size()), 0}; }

void Walker::push_others(World& world, Vec3 wished, float seconds) {
    look(world, kTouches * rules_.size());
    BodyId under;
    for (const Meeting& m : near_) {
        const float mass = world.mass(m.body);
        if (mass == 0) {
            continue;
        }
        if (on_ground_ && m.away.y > level_) {
            const Vec3 weight{0, -rules_.mass * rules_.gravity * seconds, 0};
            if (m.body == under_ && dot(wished, wished) < 0.01f) {
                world.bear(m.body, weight, m.on_body);
            } else {
                world.push(m.body, weight, m.on_body);
            }
            under = m.body;
            continue;
        }
        // What comes at it is stopped by its mass alone. Only to push it on takes strength.
        const float comes = std::max(0.0f, dot(m.velocity, m.away)), more = dot(m.velocity - wished, m.away) - comes, moves = std::min(mass, rules_.mass);
        Vec3 push = m.away * -(comes * moves + std::clamp(more * moves, 0.0f, rules_.strength * seconds));
        push.y = std::min(push.y, 0.0f);  // it lifts nothing
        if (dot(push, push) > 0) {
            world.push(m.body, push, m.on_body);
        }
    }
    under_ = under;
}

// Its feet stay where they are. It stands up only where nothing is in the way.
void Walker::crouch(const World& world, bool wanted) {
    const float height = wanted ? rules_.crouched : rules_.height;
    if (height == height_) {
        return;
    }
    const Solid solid = upright(rules_.radius, height);
    const Transform where{where_.at + Vec3{0, (height - height_) / 2, 0}, {}};
    if (height > height_) {
        near_.clear();
        world.meet(solid, where, 0, near_, {}, {.by = rules_.size()});
        if (std::ranges::any_of(near_, [&](const Meeting& m) { return m.gap < -kApart * rules_.size() / 2; })) {
            return;
        }
    }
    solid_ = solid, where_ = where, height_ = height;
}

// The one that it can hold on to where it is now, if any.
const Ladder* Walker::ladder_here(std::span<const Ladder> ladders) const {
    for (const Ladder& ladder : ladders) {
        const Vec3 from = feet() - ladder.foot;
        const float away = dot(on_flat(from), ladder.out), aside = length(on_flat(from) - ladder.out * away);
        // Also over the edge at its upper end, until it stands there.
        if (away > (from.y > ladder.height - rules_.step ? -rules_.radius - kAtLadder : 0) && away < rules_.radius + kAtLadder && aside < ladder.width / 2 && from.y > -rules_.step && from.y < ladder.height + 2 * kOverTop) {
            return &ladder;
        }
    }
    return nullptr;
}

bool Walker::holds_on(const Ladder& ladder, const WalkerWish& wish) const {
    const float towards = -dot(wish.velocity, ladder.out), top = ladder.height - static_cast<float>(feet().y - ladder.foot.y);
    if (wish.jump > 0 || towards < -0.1f) {
        return false;  // it leaps off or lets go
    }
    if (on_ground_) {
        return top < rules_.step ? wish.up < 0 : towards > 0.1f || wish.up > 0;  // from above only on the way down
    }
    return climbs_ || dot(velocity_ - ladder.velocity, ladder.out) < 0.5f;
}

void Walker::climb_ladder(World& world, const Ladder& ladder, const WalkerWish& wish, float seconds) {
    const Vec3 wished = on_flat(wish.velocity), from = feet() - ladder.foot;
    const float away = dot(on_flat(from), ladder.out), towards = -dot(wished, ladder.out), left = ladder.height + kOverTop - from.y;
    const bool pushes = towards > 0.1f, over = pushes && left < kOverTop;
    float up = std::clamp(pushes && wish.up == 0 ? 1.0f : wish.up, -1.0f, 1.0f) * rules_.climb;
    const float line = rules_.radius + kFromLadder;
    if (up < 0 && away < line - kFromLadder) {
        up = 0;  // from above it first comes out over the edge
    }
    const float across = over ? -towards : std::clamp((line - away) * kSettles, -rules_.climb, rules_.climb);
    const Vec3 aside = (wished + ladder.out * towards) * 0.5f, meant = ladder.out * across + aside + Vec3{0, up, 0} + ladder.velocity;
    velocity_ = velocity_ + (meant - velocity_) * share_of(rules_.grip, seconds);
    velocity_.y = std::min(velocity_.y, std::max(0.0f, left) / seconds + ladder.velocity.y);  // it ends at the top, and does not fly on
    glide(world, seconds);
    on_ground_ = up <= 0 && !over && find_ground(world, rules_.step);
    push_others(world, meant, seconds);
}

float Walker::under_water(const PoolSetup* water) const {
    const Place at = feet();
    if (water == nullptr || at.x < water->low.x || at.x > water->high.x || at.z < water->low.z || at.z > water->high.z || at.y < water->low.y - 1) {
        return 0;
    }
    return std::clamp(static_cast<float>(water->high.y - at.y) / height_, 0.0f, 1.0f);
}

// Would it find a place to stand on beyond what is in its way, if it were lifted out of the water?
bool Walker::finds_bank(const World& world, Vec3 way, float high) {
    const Transform before = where_;
    const Short was = short_;
    move(world, {0, high, 0}, How::slides);  // round a rim that sticks out
    const Place above = where_.at;
    move(world, unit(way) * rules_.radius, How::straight);
    const bool free = length(on_flat(where_.at - above)) > rules_.radius * 0.9f;
    where_ = before, short_ = was;
    return free;
}

// Lift is as much of its weight as is under water, times what keeps `floats` of it there when it does nothing. Against the water it moves by itself.
void Walker::swim(World& world, const PoolSetup& water, float under, const WalkerWish& wish, float seconds) {
    Vec3 wished = on_flat(wish.velocity);
    wished = wished * std::min(1.0f, rules_.swim / std::max(length(wished), kNothing));
    const Vec3 along = wished + on_flat(water.flow);
    const float share = share_of(kWaterStills, seconds);
    velocity_ = velocity_ + (Vec3{along.x, velocity_.y, along.z} - velocity_) * share;
    const float up = std::clamp(wish.up, -1.0f, 1.0f) * rules_.swim;
    if (up != 0 && (up < 0 || under > rules_.floats)) {
        velocity_.y += (up - velocity_.y) * share;
    } else {
        velocity_.y += rules_.gravity * (under / rules_.floats - 1) * seconds;
        velocity_.y -= velocity_.y * share;
    }
    if (blocked_ && dot(wished, wished) > 0.01f && finds_bank(world, wished, under * height_ + kBank)) {
        velocity_.y = std::max(velocity_.y, kClimbsOut);
    }
    const Vec3 meant = velocity_;
    const Place before = where_.at;
    glide(world, seconds);
    // Against what it would have come to: who swims against a river is slow, but nothing is in the way.
    const float comes = dot(meant, wished);
    blocked_ = comes > kNothing && dot(where_.at - before, wished) < comes * seconds / 2;
    on_ground_ = velocity_.y <= 0 && under < rules_.floats && find_ground(world, rules_.step);
    push_others(world, meant, seconds);
}

// Neither on the ground nor falling: as its speed says, along what is in the way.
void Walker::glide(const World& world, float seconds) {
    const Place from = where_.at;
    const float fast = length(velocity_);
    move(world, velocity_ * seconds, How::slides);
    velocity_ = (where_.at - from) * (1 / seconds);
    velocity_ = velocity_ * std::min(1.0f, fast / std::max(length(velocity_), kNothing));  // what it was pushed out of adds none
}

void Walker::step(World& world, const WalkerWish& wish, float seconds, const Nearby& nearby) {
    short_ = {};
    go(world, wish, seconds, nearby);
    if (short_.by > 0) {
        world.tell(Limit::walker, static_cast<double>(short_.by), short_.wall);
    }
}

void Walker::go(World& world, const WalkerWish& wish, float seconds, const Nearby& nearby) {
    crouch(world, wish.crouch);
    const Ladder* const ladder = ladder_here(nearby.ladders);
    const bool climbed = climbs_;
    climbs_ = ladder != nullptr && holds_on(*ladder, wish);
    if (climbs_) {
        swims_ = false, base_ = {};
        climb_ladder(world, *ladder, wish, seconds);
        climbs_ = !on_ground_;
        return;
    }
    if (climbed && wish.jump > 0 && ladder != nullptr) {
        velocity_ = ladder->velocity + ladder->out * kLeapsOff + Vec3{0, std::sqrt(2 * rules_.gravity * wish.jump) / 2, 0};
    }
    const float under = under_water(nearby.water);
    swims_ = under > rules_.floats || (under > (blocked_ ? 0 : kAfloat) && (!on_ground_ || wish.up > 0));
    if (swims_) {
        base_ = {};
        swim(world, *nearby.water, under, wish, seconds);
        return;
    }
    blocked_ = false;
    Vec3 wished = on_flat(wish.velocity);
    if (under > 0) {  // the deeper it wades the slower
        const float fast = length(wished), most = fast + (std::min(fast, rules_.swim) - fast) * std::min(1.0f, under / rules_.floats);
        wished = wished * (most / std::max(fast, kNothing));
    }
    walk(world, wish, wished, seconds);
}

void Walker::walk(World& world, const WalkerWish& wish, Vec3 wished, float seconds) {
    // Its own speed is what it has against the ground. That of the ground it has at once and whole, or on a turntable it would always go a little
    // the way it went before, and so outwards. In the air that from which it came still counts: who hops in a train does not fall behind.
    const Vec3 base = on_ground_ ? on_flat(carried_ + bends_ * (seconds / 2)) : base_;
    const BodyId ground = on_ground_ ? stands_on_ : BodyId{};
    // How much what it stands on can do to it: a floor all, and a crate that it lifts with one hand hardly anything.
    const float firm = ground == BodyId{} || world.mass(ground) == 0 ? 1 : world.mass(ground) / (world.mass(ground) + rules_.mass);
    const Vec3 own = on_flat(velocity_) - (on_ground_ && ground != rode_ ? base : base_);  // who steps off a sledge keeps the swing
    const float share = 1 - trig::exp(-(on_ground_ ? rules_.grip : rules_.grip_in_air) * seconds);
    const Vec3 flat = base + own + (wished - own) * share;
    const bool jumps = on_ground_ && wish.jump > 0, stood = on_ground_ && !jumps;
    // Half of the first step's gravity is added, for the height to come out right.
    const float up = jumps ? std::sqrt(2 * rules_.gravity * wish.jump) + rules_.gravity * seconds / 2 + std::max(0.0f, carried_.y) * firm : stood ? 0 : velocity_.y;
    velocity_ = {flat.x, stood ? 0 : up - rules_.gravity * seconds, flat.z};

    rode_ = stood ? ground : BodyId{}, base_ = base;

    const Place from = where_.at;
    Vec3 way = velocity_ * seconds;
    if (stood) {  // along the ground, as fast over a hill as on the flat, and with what it stands on
        way.y = -(side_.x * way.x + side_.z * way.z) / side_.y + (carried_.y > 0 ? carried_.y * firm : carried_.y) * seconds;
    }
    move(world, way, stood ? How::walks : How::slides);
    const float wanted = length(on_flat(way));
    const auto got = [&] { return dot(on_flat(where_.at - from), on_flat(way)) / std::max(wanted, kNothing); };
    if (stood && wanted > 1e-4f && got() < wanted - 1e-4f) {
        climb(world, on_flat(way) * (1 - std::max(0.0f, got()) / wanted));
    }
    on_ground_ = velocity_.y <= 0 && find_ground(world, rules_.step);
    if (stood && !on_ground_) {  // down a slope or a step
        const Transform before = where_;
        const Short was = short_;
        move(world, {0, -rules_.step, 0}, How::straight);
        on_ground_ = find_ground(world, rules_.step);
        if (!on_ground_) {  // something leans beside it, such as a crate that has just tipped over: past that, if the ground is nearly straight below
            where_ = before;
            move(world, {0, -rules_.step, 0}, How::slides);
            on_ground_ = length(on_flat(where_.at - before.at)) < rules_.radius / 2 && find_ground(world, rules_.step);
        }
        where_ = on_ground_ ? where_ : before, short_ = on_ground_ ? short_ : was;
    }
    // What it met has taken its share of the speed, or turned it: down a slope that is too steep. It has never added any.
    const Vec3 meant = velocity_;
    Vec3 went = (where_.at - from) * (1 / seconds);
    if (stood) {  // what came under its round foot has lifted it, and not thrown it: upwards it keeps what the ground and its way gave it
        went.y = std::min(went.y, std::max(0.0f, way.y / seconds));
    }
    const auto no_faster = [](Vec3 v, float than) { return v * std::min(1.0f, than / std::max(length(v), kNothing)); };
    velocity_ = on_ground_ ? no_faster(on_flat(went), length(on_flat(meant))) : no_faster(went, length(meant));
    // Nobody gets hold of a light crate to push others while standing on it, and least of all to push that crate itself: with each step both would be faster.
    push_others(world, meant - base * (1 - firm), seconds);
}

}  // namespace engine::rigid
