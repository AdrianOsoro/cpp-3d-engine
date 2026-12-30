// Joints: what each of them asks of its two bodies. How they take their turn with the contacts is in World::solve_batch().
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "engine/rigid/world_parts.hpp"

namespace engine::rigid {

namespace {

// How stiff a joint is. It gives a little, and in a long chain with a heavy end that adds up: 3 % for thirty links with twice a link's weight, 8 % with twenty
// times, swung and struck hard. Joints that do not give at all are no way out: such a chain, struck once, flew to pieces. A rope from the first link to the weight is one.
constexpr float kHertz = 60, kDamping = 10;
constexpr float kPi = std::numbers::pi_v<float>;

// Two directions across `axis` and across each other.
struct Across {
    Vec3 one, two;
};
Across across(Vec3 axis) {
    const Vec3 one = unit(std::abs(axis.x) < 0.6f ? cross(axis, {1, 0, 0}) : cross(axis, {0, 1, 0}));
    return {one, cross(axis, one)};
}
Mat3 sum(const Mat3& a, const Mat3& b) { return {{a.row[0] + b.row[0], a.row[1] + b.row[1], a.row[2] + b.row[2]}}; }
// What `loose` lets a push at `r` do to the point there: -[r] loose [r].
Mat3 lever(Vec3 r, const Mat3& loose) {
    const Mat3 c{{Vec3{0, -r.z, r.y}, Vec3{r.z, 0, -r.x}, Vec3{-r.y, r.x, 0}}};
    return c * loose * flipped(c);
}

}  // namespace

JointId World::connect(const JointSetup& s) {
    if (!alive(s.a) || !alive(s.b) || s.a == s.b || (mass(s.a) == 0 && mass(s.b) == 0)) {
        throw std::invalid_argument("a joint needs two bodies, of which one can move");
    }
    if (!(dot(s.axis, s.axis) > 0) || s.low > s.high) {
        throw std::invalid_argument("a joint needs an axis, and limits in their order");
    }
    std::uint32_t slot = static_cast<std::uint32_t>(joints_.size());
    if (free_joints_.empty()) {
        joints_.emplace_back();
    } else {
        slot = free_joints_.back();
        free_joints_.pop_back();
    }
    Joint& j = joints_[slot];
    const std::uint32_t round = j.round;
    const Transform &a = where(s.a), &b = where(s.b);
    j = Joint{};
    j.kind = s.kind, j.a = s.a.slot, j.b = s.b.slot, j.round = round, j.alive = true, j.touch = s.touch;
    j.on_a = engine::turned(back(a.turn), s.at - a.at);
    j.on_b = engine::turned(back(b.turn), (s.kind == JointKind::rope ? s.end : s.at) - b.at);
    j.axis = engine::turned(back(a.turn), unit(s.axis));
    j.lies = back(a.turn) * b.turn;
    j.low = s.low, j.high = s.high, j.breaks = s.breaks, j.motor = s.motor, j.spring = s.spring;
    pose_of(j);
    wake(s.a), wake(s.b);
    list_apart();
    return {slot, round};
}

bool World::disconnect(JointId id) {
    if (!alive(id)) {
        return false;
    }
    Joint& j = joints_[id.slot];
    wake_group(j.a), wake_group(j.b);
    j.alive = false;
    ++j.round;
    free_joints_.push_back(id.slot);
    list_apart();
    return true;
}

void World::set_motor(JointId id, Motor motor) {
    Joint& j = joints_[id.slot];
    j.motor = motor;
    wake({j.a, bodies_[j.a].round}), wake({j.b, bodies_[j.b].round});
}
void World::set_spring(JointId id, Spring spring) {
    Joint& j = joints_[id.slot];
    j.spring = spring;
    wake({j.a, bodies_[j.a].round}), wake({j.b, bodies_[j.b].round});
}

void World::list_apart() {
    apart_.clear();
    for (const Joint& j : joints_) {
        if (j.alive && !j.touch) {
            apart_.push_back(static_cast<std::uint64_t>(std::min(j.a, j.b)) << 32 | std::max(j.a, j.b));
        }
    }
    std::ranges::sort(apart_);
}

// Who is joined to something awake wakes up.
void World::wake_joined() {
    const auto active = [&](std::uint32_t i) { return bodies_[i].per_kilo > 0 && !bodies_[i].asleep; };
    for (const Joint& j : joints_) {
        if (j.alive && active(j.a) != active(j.b)) {
            wake_group(j.a), wake_group(j.b);
        }
    }
}

World::Pose World::pose_of(Joint& j) const {
    const Body &a = bodies_[j.a], &b = bodies_[j.b];
    Pose p{.ra = engine::turned(a.where.turn, j.on_a), .rb = engine::turned(b.where.turn, j.on_b), .apart = {}, .axis = engine::turned(a.where.turn, j.axis), .wrong = {}};
    p.apart = b.where.at - a.where.at + p.rb - p.ra;
    if (j.kind == JointKind::rope) {
        j.measure = length(p.apart);
        p.axis = j.measure > 1e-6f ? p.apart * (1 / j.measure) : Vec3{0, 1, 0};
        return p;
    }
    if (j.kind == JointKind::ball) {
        return p;
    }
    // By what turn, as `a` sees it, `b` has left its place.
    Quat by = back(a.where.turn) * b.where.turn * back(j.lies);
    by = by.w < 0 ? Quat{-by.x, -by.y, -by.z, -by.w} : by;
    if (j.kind == JointKind::hinge) {
        const float now = 2 * std::atan2(dot(Vec3{by.x, by.y, by.z}, j.axis), by.w);
        j.measure += std::remainder(now - j.measure, 2 * kPi);  // counted on from before, so that a wheel has no jump in it
        p.wrong = cross(p.axis, engine::turned(b.where.turn, engine::turned(back(j.lies), j.axis)));
        return p;
    }
    p.wrong = engine::turned(a.where.turn, {2 * by.x, 2 * by.y, 2 * by.z});
    if (j.kind == JointKind::slider) {
        j.measure = dot(p.apart, p.axis);
        p.ra = p.ra + p.apart;  // both are held where `b`'s point is now
    }
    return p;
}

// Each part of a step begins with the pushes of the one before.
void World::push_again(Joint& j) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    const Pose p = pose_of(j);
    const float free = j.below - j.above + j.drive + j.swing;
    const bool turns = j.kind == JointKind::hinge;
    const Vec3 push = turns ? j.hold : j.hold + p.axis * free, twist = turns ? j.twist + p.axis * free : j.twist;
    change(a, push * -1, (cross(p.ra, push) + twist) * -1);
    change(b, push, cross(p.rb, push) + twist);
}

// The way that is left: its spring, its motor and its two limits, one after another.
void World::solve_free_way(Joint& j, const Pose& p, float part, bool is_soft) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    const bool turns = j.kind == JointKind::hinge;
    const Vec3 ta = turns ? p.axis : cross(p.ra, p.axis), tb = turns ? p.axis : cross(p.rb, p.axis);
    const float per_push = 1 / ((turns ? 0 : a.per_kilo + b.per_kilo) + dot(ta, a.loose * ta) + dot(tb, b.loose * tb));
    const auto speed = [&] { return (turns ? 0 : dot(b.velocity - a.velocity, p.axis)) + dot(b.spin, tb) - dot(a.spin, ta); };
    const auto apply = [&](float by) {
        const Vec3 push = turns ? Vec3{} : p.axis * by;
        change(a, push * -1, ta * -by);
        change(b, push, tb * by);
    };
    if (j.spring.hertz > 0) {
        const Soft s = soft(j.spring.hertz, j.spring.damping, part);
        const float by = -per_push * s.share * (speed() + s.rate * (j.measure - j.spring.rest)) - s.slack * j.swing;
        j.swing += by;
        apply(by);
    }
    if (j.motor.strength > 0) {
        const float most = j.motor.strength * part, now = std::clamp(j.drive - per_push * (speed() - j.motor.speed), -most, most), by = now - j.drive;
        j.drive = now;
        apply(by);
    }
    const Soft hard = soft(std::min(kHertz, 0.25f / part), kDamping, part);
    const auto limit = [&](float& pushed, float room, float way) {  // `room` until it is reached; `way`: where it pushes to
        float wanted = 0, share = 1, slack = 0;
        if (room > 0) {
            wanted = room / part;
        } else if (is_soft) {
            wanted = hard.rate * room, share = hard.share, slack = hard.slack;
        }
        const float now = std::max(0.0f, pushed - per_push * share * (way * speed() + wanted) - slack * pushed), by = now - pushed;
        pushed = now;
        apply(way * by);
    };
    if (std::isfinite(j.low)) {
        limit(j.below, j.measure - j.low, 1);
    }
    if (std::isfinite(j.high)) {
        limit(j.above, j.high - j.measure, -1);
    }
}

void World::solve_joint(Joint& j, float part, bool is_soft) {
    const Pose p = pose_of(j);
    if (j.kind == JointKind::ball || j.kind == JointKind::weld) {
        hold_together(j, p, part, is_soft);
        return;
    }
    // A door that is stopped by its limit turns about its middle, until the hinge says otherwise: so each of the two has to hear of the other. With one
    // round a door slammed with 5 m/s went 1.8 degrees too far.
    const bool stops = std::isfinite(j.low) || std::isfinite(j.high);
    for (int round = 0; round < (stops && j.kind != JointKind::rope ? 3 : 1); ++round) {
        solve_free_way(j, p, part, is_soft);
        if (j.kind != JointKind::rope) {
            hold_together(j, p, part, is_soft);
        }
    }
}

// All that the joint takes away: first the turning, then the shared point.
void World::hold_together(Joint& j, const Pose& p, float part, bool is_soft) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    const Soft s = is_soft ? soft(std::min(kHertz, 0.25f / part), kDamping, part) : Soft{0, 1, 0};
    const Across side = across(p.axis);
    if (j.kind != JointKind::ball) {  // against turning: every way, or for a hinge the two across its axis
        const Mat3 loose = sum(a.loose, b.loose);
        const Vec3 wanted = (b.spin - a.spin + p.wrong * s.rate) * -s.share;
        Vec3 by;
        if (j.kind == JointKind::hinge) {
            const float k11 = dot(side.one, loose * side.one), k12 = dot(side.one, loose * side.two), k22 = dot(side.two, loose * side.two);
            const float w1 = dot(wanted, side.one), w2 = dot(wanted, side.two), under = 1 / (k11 * k22 - k12 * k12);
            by = side.one * ((k22 * w1 - k12 * w2) * under) + side.two * ((k11 * w2 - k12 * w1) * under);
        } else {
            by = inverse(loose) * wanted;
        }
        by = by - j.twist * s.slack;
        j.twist = j.twist + by;
        change(a, {}, by * -1);
        change(b, {}, by);
    }
    // And the shared point: every way, or for a slider the two across its axis.
    Mat3 gives = sum(lever(p.ra, a.loose), lever(p.rb, b.loose));
    const float light = a.per_kilo + b.per_kilo;
    gives = sum(gives, scaling({light, light, light}));
    const Vec3 wanted = (b.velocity + cross(b.spin, p.rb) - a.velocity - cross(a.spin, p.ra) + p.apart * s.rate) * -s.share;
    Vec3 by;
    if (j.kind == JointKind::slider) {
        const float k11 = dot(side.one, gives * side.one), k12 = dot(side.one, gives * side.two), k22 = dot(side.two, gives * side.two);
        const float w1 = dot(wanted, side.one), w2 = dot(wanted, side.two), under = 1 / (k11 * k22 - k12 * k12);
        by = side.one * ((k22 * w1 - k12 * w2) * under) + side.two * ((k11 * w2 - k12 * w1) * under);
    } else {
        by = inverse(gives) * wanted;
    }
    by = by - j.hold * s.slack;
    j.hold = j.hold + by;
    change(a, by * -1, cross(p.ra, by) * -1);
    change(b, by, cross(p.rb, by));
}

// How much each had to hold; what is too much breaks it.
void World::break_joints(float seconds) {
    const float part = seconds / static_cast<float>(rules_.parts);
    for (const std::uint32_t i : joint_order_) {
        Joint& j = joints_[i];
        const Pose p = pose_of(j);
        const float free = j.kind == JointKind::hinge ? 0 : j.below - j.above + j.drive + j.swing;
        j.pull = length(j.hold + p.axis * free) / part;
        if (j.pull > j.breaks) {
            disconnect({i, j.round});
        }
    }
}

}  // namespace engine::rigid
