// Joints: what each of them asks of its two bodies. How they take their turn with the contacts is in World::solve_batch().
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

#include "engine/base/trig.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

// How stiff a joint is. It gives a little, and in a long chain with a heavy end that adds up: 3 % for thirty links with twice a link's weight, 8 % with twenty
// times, swung and struck hard. Joints that do not give at all are no way out: such a chain, struck once, flew to pieces. A rope from the first link to the weight is one.
constexpr float kHertz = 60, kDamping = 10;
constexpr float kBackwards = -0.8f;    // cosine: a bone that leans farther than that from the middle of its cone, 143 degrees, has no twist that could be told
constexpr float kBlow = 1.0f / 60;  // seconds that a blow on a joint lasts: about half a swing of a wooden beam, as in breakable.hpp
constexpr float kGapes = 0.01f;     // metres: a joint that is so far open is told
constexpr float kPi = std::numbers::pi_v<float>;

// Two directions across `axis` and across each other.
struct Two {
    Vec3 one, two;
};
Two across(Vec3 axis) {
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

World::Across World::pair_across(Vec3 axis, const Mat3& gives) {
    const auto [one, two] = across(axis);
    const float k11 = dot(one, gives * one), k12 = dot(one, gives * two), k22 = dot(two, gives * two);
    return {one, two, k11, k12, k22, 1 / (k11 * k22 - k12 * k12)};
}
Vec3 World::Across::answer(Vec3 wanted) const {
    const float w1 = dot(wanted, one), w2 = dot(wanted, two);
    return one * ((k22 * w1 - k12 * w2) * under) + two * ((k11 * w2 - k12 * w1) * under);
}

World::Going World::going(float part, bool is_soft) const {
    constexpr float kPushOut = 3.0f;  // metres a second, at most, with which bodies leave each other
    return {part, is_soft, soft(std::min(kHertz, 0.25f / part), kDamping, part), soft(std::min(30.0f, 0.25f / part), 10, part), rules_.exact ? std::numeric_limits<float>::infinity() : kPushOut};  // for contacts the numbers are those of Box2D 3
}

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
    get_ready(j), measure_hinge(j);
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
        j.measure = std::remainder(2 * trig::atan2(dot(Vec3{by.x, by.y, by.z}, j.axis), by.w), 2 * kPi);
        p.leans = trig::atan2(sine, along);
        p.leans_about = sine > 1e-6f ? aside * (1 / sine) : across(p.axis).one;
        p.twists = along > kBackwards;
        p.axis = p.twists ? (p.axis + bone) * (1 / (1 + along)) : bone;
        return p;
    }
    if (j.kind == JointKind::hinge) {
        p.angle = 2 * trig::atan2(dot(Vec3{by.x, by.y, by.z}, j.axis), by.w);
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

// How its two bodies answer is asked three times in each part of a step and in up to three rounds, but it changes only when they turn.
void World::get_ready(Joint& j) {
    Ready& r = j.ready;
    r.pose = pose_of(j);
    const Pose& p = r.pose;
    const Body &a = bodies_[j.a], &b = bodies_[j.b];
    // What a hinge or a slider holds with lies across its axis, which has turned since. What of it would now lie along the axis nothing would take back: it
    // would go on to drive what should be free.
    if (j.kind == JointKind::hinge) {
        j.twist = j.twist - p.axis * dot(j.twist, p.axis);
    } else if (j.kind == JointKind::slider) {
        j.hold = j.hold - p.axis * dot(j.hold, p.axis);
    }
    if (j.kind == JointKind::ball) {
        if (j.motor.strength > 0) {
            r.unturn = inverse(sum(a.loose, b.loose));
        }
        if (!p.twists) {
            j.below = j.above = 0;  // the limits wait until it can: near there the axis about which it twists grows without end, and so did their push
        } else if (std::isfinite(j.low) || std::isfinite(j.high)) {
            r.free = way_of(a, b, {}, p.axis, p.axis);
        }
        if (has_cone(j.lean)) {
            r.leans = way_of(a, b, {}, p.leans_about, p.leans_about);
        }
    } else if (j.kind != JointKind::weld) {
        r.free = j.kind == JointKind::hinge ? way_of(a, b, {}, p.axis, p.axis) : way_of(a, b, p.axis, cross(p.ra, p.axis), cross(p.rb, p.axis));
    }
    if (j.kind == JointKind::rope) {
        return;  // it holds no point
    }
    if (j.kind == JointKind::hinge) {
        r.across = pair_across(p.axis, sum(a.loose, b.loose));
    } else if (j.kind != JointKind::ball) {
        r.unturn = inverse(sum(a.loose, b.loose));
    }
    const float light = a.per_kilo + b.per_kilo;
    const Mat3 gives = sum(sum(lever(p.ra, a.loose), lever(p.rb, b.loose)), scaling({light, light, light}));
    if (j.kind == JointKind::slider) {
        r.across = pair_across(p.axis, gives);
    } else {
        r.unpush = inverse(gives);
    }
}

// Counted on from before, so that a wheel has no jump in it.
void World::measure_hinge(Joint& j) {
    if (j.kind == JointKind::hinge) {
        j.measure += std::remainder(j.ready.pose.angle - j.measure, 2 * kPi);
    }
}

// The same forces as in the step before, also if the parts of this one are longer or shorter.
void World::last_for(Joint& j, float part) {
    if (j.part > 0 && j.part != part) {
        const float longer = part / j.part;
        j.hold = j.hold * longer, j.twist = j.twist * longer;
        j.below *= longer, j.above *= longer, j.drive *= longer, j.swing *= longer, j.leaned *= longer;
    }
    j.part = part;
}

// Each part of a step begins with the pushes of the one before.
void World::push_again(Joint& j) {
    measure_hinge(j);
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    const Pose& p = j.ready.pose;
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
void World::stop_at(Body& a, Body& b, const Way& way, float& pushed, float room, float side, const Going& going) {
    float wanted = 0, share = 1, slack = 0;
    if (room > 0) {
        wanted = room / going.part;
    } else if (going.is_soft) {
        wanted = going.joints.rate * room, share = going.joints.share, slack = going.joints.slack;
    }
    const float now = std::max(0.0f, pushed - way.per_speed * share * (side * speed_along(a, b, way) + wanted) - slack * pushed), by = now - pushed;
    pushed = now;
    push_along(a, b, way, side * by);
}

// The way that is left: its spring, its motor and its two limits, one after another.
void World::solve_free_way(Joint& j, const Going& going) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    const Way& way = j.ready.free;
    if (j.spring.hertz > 0) {
        const Soft s = soft(j.spring.hertz, j.spring.damping, going.part);
        const float by = -way.per_speed * s.share * (speed_along(a, b, way) + s.rate * (j.measure - j.spring.rest)) - s.slack * j.swing;
        j.swing += by;
        push_along(a, b, way, by);
    }
    if (j.motor.strength > 0) {
        const float most = j.motor.strength * going.part, now = std::clamp(j.drive - way.per_speed * (speed_along(a, b, way) - j.motor.speed), -most, most), by = now - j.drive;
        j.drive = now;
        push_along(a, b, way, by);
    }
    if (std::isfinite(j.low)) {
        stop_at(a, b, way, j.below, j.measure - j.low, 1, going);
    }
    if (std::isfinite(j.high)) {
        stop_at(a, b, way, j.above, j.high - j.measure, -1, going);
    }
}

// What keeps a shoulder from turning as it likes: its stiffness, how far it may twist, and its cone.
void World::solve_ball(Joint& j, const Going& going) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    if (j.motor.strength > 0) {
        const Vec3 wanted = j.twist + j.ready.unturn * (a.spin - b.spin);
        const float most = j.motor.strength * going.part, now = length(wanted);
        const Vec3 next = now > most ? wanted * (most / now) : wanted, by = next - j.twist;
        j.twist = next;
        change(a, {}, by * -1);
        change(b, {}, by);
    }
    if (j.ready.pose.twists && std::isfinite(j.low)) {
        stop_at(a, b, j.ready.free, j.below, j.measure - j.low, 1, going);
    }
    if (j.ready.pose.twists && std::isfinite(j.high)) {
        stop_at(a, b, j.ready.free, j.above, j.high - j.measure, -1, going);
    }
    if (has_cone(j.lean)) {
        stop_at(a, b, j.ready.leans, j.leaned, j.lean - j.ready.pose.leans, -1, going);
    }
}

void World::solve_joint(Joint& j, const Going& going) {
    measure_hinge(j);
    if (j.kind == JointKind::weld) {
        hold_together(j, going);
        return;
    }
    // A door that is stopped by its limit turns about its middle, until the hinge says otherwise: so each of the two has to hear of the other. With one
    // round a door slammed with 5 m/s went 1.8 degrees too far.
    const bool stops = std::isfinite(j.low) || std::isfinite(j.high) || has_cone(j.lean);
    for (int round = 0; round < (stops && j.kind != JointKind::rope ? 3 : 1); ++round) {
        if (j.kind == JointKind::ball) {
            solve_ball(j, going);
        } else {
            solve_free_way(j, going);
        }
        if (j.kind != JointKind::rope) {
            hold_together(j, going);
        }
    }
}

// All that the joint takes away: first the turning, then the shared point.
void World::hold_together(Joint& j, const Going& going) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    const Soft s = going.is_soft ? going.joints : Soft{0, 1, 0};
    const Pose& p = j.ready.pose;
    if (j.kind != JointKind::ball) {  // against turning: every way, or for a hinge the two across its axis
        const Vec3 wanted = (b.spin - a.spin + p.wrong * s.rate) * -s.share;
        const Vec3 by = (j.kind == JointKind::hinge ? j.ready.across.answer(wanted) : j.ready.unturn * wanted) - j.twist * s.slack;
        j.twist = j.twist + by;
        change(a, {}, by * -1);
        change(b, {}, by);
    }
    // And the shared point: every way, or for a slider the two across its axis.
    const Vec3 wanted = (b.velocity + cross(b.spin, p.rb) - a.velocity - cross(a.spin, p.ra) + p.apart * s.rate) * -s.share;
    const Vec3 by = (j.kind == JointKind::slider ? j.ready.across.answer(wanted) : j.ready.unpush * wanted) - j.hold * s.slack;
    j.hold = j.hold + by;
    change(a, by * -1, cross(p.ra, by) * -1);
    change(b, by, cross(p.rb, by));
}

// What it passes on in one part of a step is what it began with and what both rounds added: that which it has at the end. The world stops things at once, so
// that force alone says only when in the step something struck: the same blow was 30 N or 1790. So each part counts only as much as it is of kBlow.
void World::add_up(Joint& j, float part) {
    const Pose& p = j.ready.pose;
    const float free = j.below - j.above + j.drive + j.swing, now = std::min(1.0f, part / kBlow);  // free: along its axis a push, or about it a turning
    const bool turns = j.kind == JointKind::hinge || j.kind == JointKind::ball;
    const Vec3 push = turns ? j.hold : j.hold + p.axis * free, turning = turns ? j.twist + p.axis * free - p.leans_about * j.leaned : j.twist;
    j.passed = j.passed + push, j.passed_turning = j.passed_turning + turning;
    j.strains = j.strains + (push * (1 / part) - j.strains) * now, j.strains_turning = j.strains_turning + (turning * (1 / part) - j.strains_turning) * now;
    j.most = std::max(j.most, length(j.strains)), j.most_turning = std::max(j.most_turning, length(j.strains_turning));
}

// How far the two are from where it holds them.
float World::gapes(const Joint& j) {
    const Pose& p = j.ready.pose;
    if (j.kind == JointKind::rope) {
        return std::max({0.0f, j.measure - j.high, j.low - j.measure});
    }
    return length(j.kind == JointKind::slider ? p.apart - p.axis * dot(p.apart, p.axis) : p.apart);
}

// How much each had to hold; what is too much breaks it.
void World::break_joints(float seconds) {
    for (const std::uint32_t i : joint_order_) {
        Joint& j = joints_[i];
        measure_hinge(j);
        if (const float open = gapes(j); open > kGapes) {
            told_.push_back({Limit::joint_open, static_cast<double>(open), body_of(bodies_[j.a].per_kilo > 0 ? j.a : j.b)});
        }
        j.pull = length(j.passed) / seconds, j.turning = length(j.passed_turning) / seconds;
        const bool breaks = j.most > j.breaks || j.most_turning > j.breaks_turning;
        j.passed = j.passed_turning = {}, j.most = j.most_turning = 0;
        if (breaks) {
            disconnect({i, j.round});
        }
    }
}

}  // namespace engine::rigid
