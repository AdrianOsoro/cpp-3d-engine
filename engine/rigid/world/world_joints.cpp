// Joints: what each of them asks of its two bodies. How they take their turn with the contacts is in World::solve_batch().
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "engine/rigid/world/world_parts.hpp"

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

// The shortest turn that makes `from` point along `to`; both have length 1.
Quat turn_between(Vec3 from, Vec3 to) {
    const float along = dot(from, to);
    if (along < -0.9999f) {
        const Vec3 any = across(from).one;
        return {any.x, any.y, any.z, 0};
    }
    const Vec3 c = cross(from, to);
    return evened({c.x, c.y, c.z, 1 + along});
}
bool has_cone(float lean) { return std::isfinite(lean); }

}  // namespace

JointId World::connect(const JointSetup& setup) {
    if (!alive(setup.a) || !alive(setup.b)) {
        throw std::invalid_argument("a joint needs two bodies that are there");
    }
    JointSetup s = setup;
    s.a = whole(s.a), s.b = whole(s.b);  // it holds a limb by its whole
    if (!alive(s.a) || !alive(s.b) || s.a == s.b || (mass(s.a) == 0 && mass(s.b) == 0)) {
        throw std::invalid_argument("a joint needs two bodies, of which one can move");
    }
    if (!(dot(s.axis, s.axis) > 0) || s.low > s.high) {
        throw std::invalid_argument("a joint needs an axis, and limits in their order");
    }
    if (has_cone(s.lean) && (s.kind != JointKind::ball || s.lean < 0 || s.lean > 3)) {
        throw std::invalid_argument("only a ball joint has a cone, of 0 to 3 radians");  // straight backwards it could not say to which side it leans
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
    if (s.kind == JointKind::ball && dot(s.towards, s.towards) > 0) {
        // Its place is where the bone lies in the middle of the cone. What it leans and twists is counted from there.
        const Vec3 middle = engine::turned(back(a.turn), unit(s.towards));
        j.lies = turn_between(j.axis, middle) * j.lies;
        j.axis = middle;
    }
    j.lean = s.lean;
    j.low = s.low, j.high = s.high, j.breaks = s.breaks, j.breaks_turning = s.breaks_turning, j.motor = s.motor, j.spring = s.spring;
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

// Whom the joints change something for: the two of each do not touch each other, and all that hang together are a family.
void World::list_apart() {
    apart_.clear();
    std::ranges::for_each(bodies_, [](Body& b) { b.family = UINT32_MAX; });
    for (bool changes = true; changes;) {
        changes = false;
        for (const Joint& j : joints_) {
            Body &a = bodies_[j.a], &b = bodies_[j.b];
            if (j.alive && a.per_kilo > 0 && b.per_kilo > 0) {
                const std::uint32_t least = std::min({a.family, b.family, j.a, j.b});
                changes = changes || a.family != least || b.family != least;
                a.family = b.family = least;
            }
        }
    }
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
    if (j.kind == JointKind::ball && !has_cone(j.lean) && !std::isfinite(j.low) && !std::isfinite(j.high)) {
        return p;
    }
    // By what turn, as `a` sees it, `b` has left its place.
    Quat by = back(a.where.turn) * b.where.turn * back(j.lies);
    by = by.w < 0 ? Quat{-by.x, -by.y, -by.z, -by.w} : by;
    if (j.kind == JointKind::ball) {
        // First it twists, then it leans ("swing and twist"). The bone twists as fast as the two turn about the line halfway between where it
        // points and the middle of the cone.
        const Vec3 bone = engine::turned(b.where.turn, engine::turned(back(j.lies), j.axis)), aside = cross(p.axis, bone);
        const float along = dot(p.axis, bone), sine = length(aside);
        j.measure = std::remainder(2 * std::atan2(dot(Vec3{by.x, by.y, by.z}, j.axis), by.w), 2 * kPi);
        p.leans = std::atan2(sine, along);
        p.leans_about = sine > 1e-6f ? aside * (1 / sine) : across(p.axis).one;
        p.axis = (p.axis + bone) * (1 / std::max(1 + along, 0.01f));
        return p;
    }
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
    const bool turns = j.kind == JointKind::hinge || j.kind == JointKind::ball;
    const Vec3 push = turns ? j.hold : j.hold + p.axis * free, twist = turns ? j.twist + p.axis * free - p.leans_about * j.leaned : j.twist;
    change(a, push * -1, (cross(p.ra, push) + twist) * -1);
    change(b, push, cross(p.rb, push) + twist);
}

World::Way World::way_of(const Body& a, const Body& b, Vec3 along, Vec3 turns_a, Vec3 turns_b) {
    return {along, turns_a, turns_b, 1 / (dot(along, along) * (a.per_kilo + b.per_kilo) + dot(turns_a, a.loose * turns_a) + dot(turns_b, b.loose * turns_b))};
}
float World::speed_along(const Body& a, const Body& b, const Way& way) { return dot(b.velocity - a.velocity, way.along) + dot(b.spin, way.turns_b) - dot(a.spin, way.turns_a); }
void World::push_along(Body& a, Body& b, const Way& way, float by) {
    change(a, way.along * -by, way.turns_a * -by);
    change(b, way.along * by, way.turns_b * by);
}

// A limit. `room`: how much of the way is left until it is reached; `side`: 1 if it pushes forwards, -1 if back; `pushed`: what it did so far in this step.
void World::stop_at(Body& a, Body& b, const Way& way, float& pushed, float room, float side, float part, bool is_soft) {
    float wanted = 0, share = 1, slack = 0;
    if (room > 0) {
        wanted = room / part;
    } else if (is_soft) {
        const Soft hard = soft(std::min(kHertz, 0.25f / part), kDamping, part);
        wanted = hard.rate * room, share = hard.share, slack = hard.slack;
    }
    const float now = std::max(0.0f, pushed - way.per_speed * share * (side * speed_along(a, b, way) + wanted) - slack * pushed), by = now - pushed;
    pushed = now;
    push_along(a, b, way, side * by);
}

// The way that is left: its spring, its motor and its two limits, one after another.
void World::solve_free_way(Joint& j, const Pose& p, float part, bool is_soft) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    const bool turns = j.kind == JointKind::hinge;
    const Way way = turns ? way_of(a, b, {}, p.axis, p.axis) : way_of(a, b, p.axis, cross(p.ra, p.axis), cross(p.rb, p.axis));
    if (j.spring.hertz > 0) {
        const Soft s = soft(j.spring.hertz, j.spring.damping, part);
        const float by = -way.per_speed * s.share * (speed_along(a, b, way) + s.rate * (j.measure - j.spring.rest)) - s.slack * j.swing;
        j.swing += by;
        push_along(a, b, way, by);
    }
    if (j.motor.strength > 0) {
        const float most = j.motor.strength * part, now = std::clamp(j.drive - way.per_speed * (speed_along(a, b, way) - j.motor.speed), -most, most), by = now - j.drive;
        j.drive = now;
        push_along(a, b, way, by);
    }
    if (std::isfinite(j.low)) {
        stop_at(a, b, way, j.below, j.measure - j.low, 1, part, is_soft);
    }
    if (std::isfinite(j.high)) {
        stop_at(a, b, way, j.above, j.high - j.measure, -1, part, is_soft);
    }
}

// What keeps a shoulder from turning as it likes: its stiffness, how far it may twist, and its cone.
void World::solve_ball(Joint& j, const Pose& p, float part, bool is_soft) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    if (j.motor.strength > 0) {
        const Vec3 wanted = j.twist + inverse(sum(a.loose, b.loose)) * (a.spin - b.spin);
        const float most = j.motor.strength * part, now = length(wanted);
        const Vec3 next = now > most ? wanted * (most / now) : wanted, by = next - j.twist;
        j.twist = next;
        change(a, {}, by * -1);
        change(b, {}, by);
    }
    if (std::isfinite(j.low) || std::isfinite(j.high)) {
        const Way twists = way_of(a, b, {}, p.axis, p.axis);
        if (std::isfinite(j.low)) {
            stop_at(a, b, twists, j.below, j.measure - j.low, 1, part, is_soft);
        }
        if (std::isfinite(j.high)) {
            stop_at(a, b, twists, j.above, j.high - j.measure, -1, part, is_soft);
        }
    }
    if (has_cone(j.lean)) {
        stop_at(a, b, way_of(a, b, {}, p.leans_about, p.leans_about), j.leaned, j.lean - p.leans, -1, part, is_soft);
    }
}

void World::solve_joint(Joint& j, float part, bool is_soft) {
    const Pose p = pose_of(j);
    if (j.kind == JointKind::weld) {
        hold_together(j, p, part, is_soft);
        return;
    }
    // A door that is stopped by its limit turns about its middle, until the hinge says otherwise: so each of the two has to hear of the other. With one
    // round a door slammed with 5 m/s went 1.8 degrees too far.
    const bool stops = std::isfinite(j.low) || std::isfinite(j.high) || has_cone(j.lean);
    for (int round = 0; round < (stops && j.kind != JointKind::rope ? 3 : 1); ++round) {
        if (j.kind == JointKind::ball) {
            solve_ball(j, p, part, is_soft);
        } else {
            solve_free_way(j, p, part, is_soft);
        }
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
    const float part = seconds / static_cast<float>(parts_of(true));
    for (const std::uint32_t i : joint_order_) {
        Joint& j = joints_[i];
        const Pose p = pose_of(j);
        const float free = j.below - j.above + j.drive + j.swing;  // along its axis a push, or about it a turning
        const bool turns = j.kind == JointKind::hinge || j.kind == JointKind::ball;
        j.pull = length(j.hold + p.axis * (turns ? 0 : free)) / part;
        j.turning = length(turns ? j.twist + p.axis * free - p.leans_about * j.leaned : j.twist) / part;
        if (j.pull > j.breaks || j.turning > j.breaks_turning) {
            disconnect({i, j.round});
        }
    }
}

}  // namespace engine::rigid
