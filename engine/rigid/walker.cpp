#include "engine/rigid/walker.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "engine/rigid/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr float kApart = 0.01f;     // metres that it keeps from everything. Without it a wall that it slides along would stop it now and then
constexpr float kTouches = 0.01f;   // metres on top of that, at which it still stands
constexpr float kProbe = 0.05f;     // metres: the ball that feels for the floor
constexpr float kRises = 0.005f;    // metres: less is no step
constexpr float kNothing = 1e-6f;
constexpr int kTurns = 6;           // so often it may meet something new in one step

Vec3 on_flat(Vec3 v) { return {v.x, 0, v.z}; }

}  // namespace

Walker::Walker(Place feet, WalkerRules rules)
    : rules_(rules), solid_{.shape = Shape::capsule, .half = {rules.radius, std::max(0.0f, rules.height / 2 - rules.radius), 0}}, level_(std::cos(rules.steepest)), where_{feet + Vec3{0, rules.height / 2 + kApart, 0}, {}} {}

Place Walker::feet() const { return where_.at + Vec3{0, -(rules_.height / 2 + kApart), 0}; }

void Walker::look(const World& world, float reach) {
    near_.clear();
    world.meet(solid_, where_, reach + kApart, near_);
    walls_.clear();
    for (const Meeting& m : near_) {
        walls_.push_back({m.away, m.gap - kApart});
        // Ground that is too steep is also an upright wall, or one would slide up it.
        if (const float flat = length(on_flat(m.away)); m.away.y > 0.01f && too_steep(m.away)) {
            walls_.push_back({on_flat(m.away) * (1 / flat), std::max(0.0f, m.gap - kApart) / flat});
        }
    }
}

// How far it gets of `way`: up to the first wall, then along that, and between two along the line in which they meet.
Vec3 Walker::slide(Vec3 way, How how) const {
    Vec3 gone, left = way;
    std::array<Vec3, kTurns> met;
    std::size_t many = 0;
    float time = 1;
    while (many < met.size()) {
        const Wall* first = nullptr;
        float when = time;
        for (const Wall& w : walls_) {
            const float towards = -dot(left, w.out);
            if (towards < kNothing) {
                continue;
            }
            if (const float t = std::max(0.0f, w.gap + dot(gone, w.out)) / towards; t < when) {
                first = &w, when = t;
            }
        }
        gone = gone + left * when;
        time -= when;
        if (first == nullptr || time <= 0 || how == How::straight) {
            return gone;
        }
        const Vec3 out = first->out;
        if (how == How::walks && !too_steep(out)) {  // up onto the next slope, as fast on the flat as before
            left.y = -(left.x * out.x + left.z * out.z) / out.y;
        } else {
            left = left - out * dot(left, out);
        }
        for (std::size_t i = 0; i < many; ++i) {
            if (dot(left, met[i]) < -kNothing) {
                const Vec3 line = cross(out, met[i]);
                left = dot(line, line) > kNothing ? unit(line) * dot(way, unit(line)) : Vec3{};
            }
        }
        met[many++] = out;
        if (dot(left, way) <= 0 || std::any_of(met.begin(), met.begin() + static_cast<std::ptrdiff_t>(many), [&](Vec3 m) { return dot(left, m) < -1e-4f; })) {
            return gone;  // a corner
        }
    }
    return gone;
}

void Walker::move(const World& world, Vec3 way, How how) {
    const float most = rules_.radius / 2;  // at once: what is near is known for so far only, and nothing thin may be jumped over
    const int parts = std::max(1, static_cast<int>(std::ceil(length(way) / most)));
    const Vec3 each = way * (1 / static_cast<float>(parts));
    for (int i = 0; i < parts; ++i) {
        look(world, length(each));
        // First out of what it is in.
        for (int turn = 0; turn < 4; ++turn) {
            const auto deepest = std::ranges::min_element(walls_, {}, &Wall::gap);
            if (deepest == walls_.end() || deepest->gap > -kNothing) {
                break;
            }
            const Vec3 out = deepest->out * -deepest->gap;
            where_.at = where_.at + out;
            for (Wall& w : walls_) {
                w.gap += dot(out, w.out);
            }
        }
        const Vec3 gone = slide(each, how);
        where_.at = where_.at + gone;
        if (dot(gone, gone) < kNothing * kNothing) {
            return;
        }
    }
}

bool Walker::find_ground(const World& world, float deep) {
    look(world, kTouches);
    const Meeting* best = nullptr;
    for (const Meeting& m : near_) {
        best = m.away.y > (best == nullptr ? 0.01f : best->away.y) ? &m : best;
    }
    if (best == nullptr) {
        return false;
    }
    const Vec3 away = best->away;
    carried_ = best->velocity;
    side_ = too_steep(away) ? Vec3{0, 1, 0} : away;
    // Between two steep sides one stands as well, if there is no way down; and on the edge of a step, which its round foot meets at a slant.
    return !too_steep(away) || slide({0, -0.1f, 0}, How::slides).y > -0.02f || floor_below(world, deep);
}

// Is what lies straight below its middle, no deeper than `deep`, something to stand on? Asked with a small ball.
bool Walker::floor_below(const World& world, float deep) {
    near_.clear();
    world.meet({.shape = Shape::ball, .half = {kProbe, 0, 0}}, {feet() + Vec3{0, kProbe, 0}, {}}, deep, near_);
    float least = deep;
    bool stands = false;
    for (const Meeting& m : near_) {
        if (m.away.y > 0.01f && m.gap / m.away.y < least) {
            least = m.gap / m.away.y, stands = !too_steep(m.away);
        }
    }
    return stands;
}

// Up, ahead and down again. Kept only if that ends on ground, and farther ahead than before.
bool Walker::climb(const World& world, Vec3 way) {
    const Transform before = where_;
    move(world, {0, rules_.step, 0}, How::straight);
    const Place high = where_.at;
    move(world, way, How::slides);
    const Vec3 ahead = on_flat(where_.at - high);
    if (dot(ahead, way) > 0.1f * dot(way, way)) {
        move(world, {0, before.at.y > where_.at.y ? 0.0f : -static_cast<float>(where_.at.y - before.at.y), 0}, How::straight);
        // Higher than before; and the floor that it came from is no floor to climb onto.
        const auto stands_higher = [&] {
            const float higher = static_cast<float>(where_.at.y - before.at.y);
            return higher > kRises && find_ground(world, higher - kRises);
        };
        const Transform there = where_;
        if (stands_higher()) {
            return true;
        }
        // On the edge of a step its round foot meets the ground at a slant. Is there level ground a little farther on?
        move(world, {0, static_cast<float>(high.y - where_.at.y), 0}, How::straight);
        move(world, unit(way) * rules_.radius, How::slides);
        move(world, {0, static_cast<float>(before.at.y - where_.at.y), 0}, How::straight);
        if (there.at.y > before.at.y && stands_higher()) {
            where_ = there;
            return true;
        }
    }
    where_ = before;
    return false;
}

void Walker::push_others(World& world, Vec3 wished, float seconds) {
    look(world, kTouches);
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

void Walker::step(World& world, const WalkerWish& wish, float seconds) {
    const Vec3 wished = on_flat(wish.velocity), base = on_ground_ ? on_flat(carried_) : Vec3{};
    const float share = 1 - std::exp(-(on_ground_ ? rules_.grip : rules_.grip_in_air) * seconds);
    const Vec3 flat = on_flat(velocity_) + (wished + base - on_flat(velocity_)) * share;
    const bool jumps = on_ground_ && wish.jump > 0, stood = on_ground_ && !jumps;
    // Half of the first step's gravity is added, for the height to come out right.
    const float up = jumps ? std::sqrt(2 * rules_.gravity * wish.jump) + rules_.gravity * seconds / 2 + std::max(0.0f, carried_.y) : stood ? 0 : velocity_.y;
    velocity_ = {flat.x, stood ? 0 : up - rules_.gravity * seconds, flat.z};

    const Place from = where_.at;
    Vec3 way = velocity_ * seconds;
    if (stood) {  // along the ground, as fast over a hill as on the flat, and with what it stands on
        way.y = -(side_.x * way.x + side_.z * way.z) / side_.y + carried_.y * seconds;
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
        move(world, {0, -rules_.step, 0}, How::straight);
        on_ground_ = find_ground(world, rules_.step);
        where_ = on_ground_ ? where_ : before;
    }
    // What it met has taken its share of the speed, or turned it: down a slope that is too steep. It has never added any.
    const Vec3 went = (where_.at - from) * (1 / seconds), meant = velocity_;
    const auto no_faster = [](Vec3 v, float than) { return v * std::min(1.0f, than / std::max(length(v), kNothing)); };
    velocity_ = on_ground_ ? no_faster(on_flat(went), length(on_flat(meant))) : no_faster(went, length(meant));
    push_others(world, meant, seconds);
}

}  // namespace engine::rigid
