#include "engine/rigid/world/world.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <utility>

#include "engine/rigid/shapes/weight.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr float kSink = 0.0025f;       // metres that bodies may lie in each other: so that a point that carries does not come and go
constexpr float kPushOut = 3.0f;       // metres a second, at most, with which bodies leave each other
constexpr float kBounceFrom = 1.0f;    // slower than that nothing bounces, or it would never lie still
constexpr int kMostGoes = 16;          // in which a fast body turns in one part of a step: with four parts, 3016 radians a second
constexpr float kLighter = 1.0f / 8;   // by more than that the turning of a body does not change how hard it is to push at a point
constexpr int kMostGoesJoined = 2;     // the same with joints, 754 radians a second with eight parts: they are solved once in a part, and what turns farther meanwhile drives them
constexpr std::uint32_t kEnough = 64;  // bodies and contacts that are worth asking a thread for

}  // namespace

void World::set_loose(Body& b) {
    if (b.per_kilo > 0) {
        const Mat3 r = matrix(b.where.turn);
        b.loose = r * scaling({1 / b.heavy.x, 1 / b.heavy.y, 1 / b.heavy.z}) * flipped(r);
    } else {
        b.loose = scaling({0, 0, 0});
    }
}

std::uint32_t World::take_slot() {
    std::uint32_t slot = static_cast<std::uint32_t>(bodies_.size());
    if (free_.empty()) {
        bodies_.emplace_back();
    } else {
        slot = free_.back();
        free_.pop_back();
    }
    const std::uint32_t round = bodies_[slot].round;
    bodies_[slot] = Body{};
    bodies_[slot].round = round, bodies_[slot].lead = slot, bodies_[slot].alive = true;
    return slot;
}

// All but its weight and its speed.
void World::dress(Body& b, const Setup& s) {
    b.where = {s.where.at, evened(s.where.turn)};
    b.solid = s.solid;
    b.layers = s.layers;
    b.friction = s.friction, b.bounce = s.bounce, b.rolling = s.solid.shape == Shape::box ? 0 : s.rolling * s.solid.half.x;
    b.reach = s.solid.shape == Shape::ball ? s.solid.half.x : s.solid.shape == Shape::capsule ? s.solid.half.x + s.solid.half.y : length(s.solid.half);
    if (s.ground) {
        b.ground = s.ground;
        b.solid = {.half = (s.ground->high() - s.ground->low()) * 0.5f};
        b.rolling = 0;
    }
}

BodyId World::add(const Setup& s) {
    const std::uint32_t slot = take_slot();
    Body& b = bodies_[slot];
    dress(b, s);
    if (const Weight weight = weight_of(s.solid, s.density); weight.mass > 0 && !s.ground) {
        b.per_kilo = 1 / weight.mass, b.heavy = weight.heavy;
        b.velocity = s.velocity, b.spin = s.spin;
        is_awake(slot);
    }
    set_loose(b);
    still_.put(slot, place_of(slot, During::last_step));
    ++alive_;
    return {slot, b.round};
}

bool World::remove(BodyId id) {
    if (!alive(id) || bodies_[id.slot].lead != id.slot) {
        return false;
    }
    for (const Contact& c : contacts_) {
        if (c.a == id.slot || c.b == id.slot) {
            wake_group(c.a == id.slot ? c.b : c.a);
        }
    }
    std::erase_if(contacts_, [&](const Contact& c) { return c.a == id.slot || c.b == id.slot; });
    for (std::uint32_t i = 0; i < joints_.size(); ++i) {
        if (joints_[i].alive && (joints_[i].a == id.slot || joints_[i].b == id.slot)) {
            disconnect({i, joints_[i].round});
        }
    }
    is_gone(id.slot);
    std::vector<std::uint32_t> all = std::move(bodies_[id.slot].limbs);
    all.push_back(id.slot);
    for (const std::uint32_t slot : all) {
        if (still_.has(slot)) {
            still_.take_out(slot);
        } else {
            awake_places_.take_out(slot);
        }
        bodies_[slot].alive = false;
        ++bodies_[slot].round;
        bodies_[slot].ground.reset();
        free_.push_back(slot);
    }
    --alive_;
    return true;
}

Vec3 World::angular_momentum(BodyId id) const {
    const Body& b = lead(id);
    const Vec3 own = engine::turned(back(b.where.turn), b.spin);
    return engine::turned(b.where.turn, {own.x * b.heavy.x, own.y * b.heavy.y, own.z * b.heavy.z});
}

// Where a point of contact has got to since it was found. On a corner it turns with the body; under something round it stays where it is, and of a capsule
// only the place along its line turns.
Vec3 World::arm(const Body& b, Vec3 point) {
    if (b.solid.shape == Shape::ball) {
        return point;
    }
    if (b.solid.shape == Shape::capsule) {
        const Vec3 now = engine::turned(b.where.turn, {0, 1, 0}), then = engine::turned(back(b.turned), now);
        const float along = std::clamp(dot(point, then), -b.solid.half.y, b.solid.half.y);
        return point + (now - then) * along;
    }
    return engine::turned(b.turned, point);
}

void World::find_arms(Contact& c) const {
    const Body &a = bodies_[c.a], &b = bodies_[c.b];
    for (int i = 0; i < c.count; ++i) {
        Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        p.arm_a = arm(a, p.on_a), p.arm_b = arm(b, p.on_b);
    }
}

void World::begin(Contact& c, float part) {
    find_arms(c);
    // It begins with the force of the step before, and how long a part is may have changed: by another step, or since something with joints has come to it.
    const float longer = c.part > 0 && c.part != part ? part / c.part : 1;
    c.part = part;
    const Body &a = bodies_[c.a], &b = bodies_[c.b];
    const auto gives = [&](const Contact::Point& p, Vec3 way) {
        const Vec3 ta = cross(p.on_a, way), tb = cross(p.on_b, way);
        return a.per_kilo + b.per_kilo + dot(ta, a.loose * ta) + dot(tb, b.loose * tb);
    };
    const Vec3 side = unit(std::abs(c.away.x) < 0.6f ? cross(c.away, {1, 0, 0}) : cross(c.away, {0, 1, 0})), other = cross(c.away, side);
    for (int i = 0; i < c.count; ++i) {
        Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        const float was = p.per_push;
        p.per_push = 1 / gives(p, c.away);
        if (p.per_push < was * kLighter) {  // what lay on one of them has gone, see find_loads(): with the push that held that up it would be shot away
            p.push *= p.per_push / was, p.rub = p.rub * (p.per_push / was);
        }
        p.per_rub = 1 / std::max(gives(p, side), gives(p, other));  // the heavier way for both: a little slower, never too much
        p.rest = p.gap - dot(p.on_b - p.on_a, c.away);
        p.coming = dot(b.velocity + cross(b.spin, p.on_b) - a.velocity - cross(a.spin, p.on_a), c.away);
        p.push *= longer, p.rub = p.rub * longer;
        p.most_push = 0, p.given = {};
    }
}

void World::push_again(Contact& c) {
    Body &a = bodies_[c.a], &b = bodies_[c.b];
    for (int i = 0; i < c.count; ++i) {
        const Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        const Vec3 push = c.away * p.push + p.rub, ra = p.arm_a, rb = p.arm_b;
        change(a, push * -1, cross(ra, push) * -1);
        change(b, push, cross(rb, push));
    }
}

void World::solve(Contact& c, const Going& going) {
    // Their speeds are copies until the end: the compiler cannot know that no point of a contact lies in a body, and would write and read them
    // anew for each push.
    Faster a(bodies_[c.a]), b(bodies_[c.b]);
    const Vec3 away = c.away;
    const float part = going.part;
    const bool is_soft = going.is_soft;
    const Soft& spring = going.contacts;
    const auto apply = [&](Vec3 ra, Vec3 rb, Vec3 push) {
        a.change(push * -1, cross(ra, push) * -1);
        b.change(push, cross(rb, push));
    };
    // All points of a contact look at the same speeds and push at once. One after another, the first corner always gets the most, and a
    // straight tower creeps 8 mm to the side while it settles; so it stays where it is. Each takes only a share of its push, or
    // together they would push too much: below 2 / count it can never build up.
    const float each = c.count == 1 ? 1.0f : c.count == 2 ? 0.7f : 0.45f;
    Vec3 all, turn_a, turn_b;
    for (int i = 0; i < c.count; ++i) {
        Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        const Vec3 ra = p.arm_a, rb = p.arm_b;
        const float gap = p.rest + dot(b.body.moved - a.body.moved + rb - ra, away);
        float wanted = 0, share = 1, slack = 0;
        if (gap > 0) {
            wanted = gap / part;  // it may still come nearer by just that much: so a fast body stops at the wall, not behind it
        } else if (is_soft) {
            wanted = std::max(spring.rate * std::min(0.0f, gap + kSink), -kPushOut);
            share = spring.share, slack = spring.slack;
        }
        const float speed = dot(b.velocity + cross(b.spin, rb) - a.velocity - cross(a.spin, ra), away);
        const float now = std::max(0.0f, p.push - each * (p.per_push * share * (speed + wanted) + slack * p.push)), by = now - p.push;
        p.push = now;
        p.most_push = std::max(p.most_push, now);
        const Vec3 push = away * by;
        all = all + push, turn_a = turn_a + cross(ra, push), turn_b = turn_b + cross(rb, push);
    }
    a.change(all * -1, turn_a * -1);
    b.change(all, turn_b);
    for (int i = 0; i < c.count; ++i) {
        Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        const Vec3 ra = p.arm_a, rb = p.arm_b;
        const Vec3 speed = b.velocity + cross(b.spin, rb) - a.velocity - cross(a.spin, ra);
        Vec3 rub = p.rub - (speed - away * dot(speed, away)) * p.per_rub;
        const float most = c.friction * p.push, is = length(rub);
        if (is > most) {
            rub = rub * (is > 0 ? most / is : 0);
        }
        const Vec3 by = rub - p.rub;
        p.rub = rub;
        apply(ra, rb, by);
        p.given = is_soft ? p.given : p.given + away * p.push + rub;
    }
    if (c.rolling > 0 && !is_soft) {  // a ball: what turns against each other is slowed, at most until it stands
        const Vec3 turns = b.spin - a.spin;
        const float is = length(turns), most = c.rolling * c.point[0].push;
        if (is > 0) {
            const Vec3 about = turns * (1 / is);
            const float stops = is / dot(about, a.body.loose * about + b.body.loose * about);
            const Vec3 by = about * std::min(most, stops);
            a.change({}, by);
            b.change({}, by * -1);
        }
    }
    a.keep(), b.keep();
}

// Moves and turns a body. One that nobody touches keeps its angular momentum, but not its spin: a thrown plank wobbles. So the momentum
// is held, and the spin follows from how the body lies in the middle of the way (the midpoint rule).
void World::turn_on(Body& b, float part) {
    const Vec3 by = b.velocity * part;
    b.where.at = b.where.at + by;
    b.moved = b.moved + by;
    const auto turn = [&](Quat q, Vec3 spin, float seconds) {
        const float half = seconds / 2;
        const Quat d = Quat{spin.x * half, spin.y * half, spin.z * half, 0} * q;
        return evened({q.x + d.x, q.y + d.y, q.z + d.z, q.w + d.w});
    };
    const auto momentum = [&](Quat q, Vec3 spin) {
        const Vec3 own = engine::turned(back(q), spin);
        return engine::turned(q, {own.x * b.heavy.x, own.y * b.heavy.y, own.z * b.heavy.z});
    };
    const auto spin_of = [&](Quat q, Vec3 m) {
        const Vec3 own = engine::turned(back(q), m);
        return engine::turned(q, {own.x / b.heavy.x, own.y / b.heavy.y, own.z / b.heavy.z});
    };
    // Not more than an eighth of a round at once, or the formula turns it less far than its spin says: what is faster is turned in several goes. They
    // have an end, and only what would need more is slowed.
    const float most = std::numbers::pi_v<float> / 4 / part;
    const float limit = most * static_cast<float>(b.family == UINT32_MAX ? kMostGoes : kMostGoesJoined);
    if (const float fast = length(b.spin); fast > limit) {
        b.spin = b.spin * (limit / fast);
        b.slowed = true;
    }
    // The middle of the way is guessed with the spin at its beginning, and where it turns far also with the one that this gives. Without that a plank with
    // 100 radians a second took energy from nowhere until it whirled about its thinnest axis with 680.
    const int guesses = length(b.spin) * part > std::numbers::pi_v<float> / 16 ? 2 : 1;
    const int goes = static_cast<int>(std::min(std::max(1.0f, std::ceil(length(b.spin) / most)), static_cast<float>(kMostGoes)));
    const Quat was = b.where.turn;
    for (int i = 0; i < goes; ++i) {
        const float some = part / static_cast<float>(goes);
        const Quat from = b.where.turn;
        if (b.solid.shape == Shape::ball) {
            b.where.turn = turn(from, b.spin, some);
        } else {
            const Vec3 m = momentum(from, b.spin), before = spin_of(from, m);
            Vec3 spin = b.spin;
            for (int guess = 0; guess < guesses; ++guess) {
                spin = spin_of(turn(from, spin, some / 2), m);
            }
            b.where.turn = turn(from, spin, some);
            // Only what changes is added. To and from the momentum the spin is rounded each time, always the same way: taken as it came out, a plank that
            // turned about its middle axis had 2 % more energy after 13 s at 960 steps a second.
            b.spin = b.spin + (spin_of(b.where.turn, m) - before);
        }
    }
    b.turned = evened(b.where.turn * back(was) * b.turned);
    set_loose(b);
}

std::uint32_t World::island(std::uint32_t slot) {
    while (root_[slot] != slot) {
        slot = root_[slot] = root_[root_[slot]];
    }
    return slot;
}

// Bodies that touch, lean on each other or are joined, directly or through others, are one island (union-find), named after its lowest slot. What never moves joins nobody.
void World::find_islands() {
    root_.resize(bodies_.size());
    std::iota(root_.begin(), root_.end(), 0u);
    const auto join = [&](std::uint32_t one, std::uint32_t two) {
        if (bodies_[one].per_kilo > 0 && bodies_[two].per_kilo > 0) {
            const std::uint32_t a = island(one), b = island(two);
            root_[std::max(a, b)] = std::min(a, b);
        }
    };
    for (const Contact& c : contacts_) {
        join(c.a, c.b);
    }
    for (const Joint& j : joints_) {
        if (j.alive) {
            join(j.a, j.b);
        }
    }
    for (const auto& [one, two] : leaning_) {
        if (alive(one) && alive(two)) {
            join(bodies_[one.slot].lead, bodies_[two.slot].lead);
        }
    }
    leaning_.clear();
    // The bodies and contacts that are awake, island by island; within one as they were.
    const auto of = [&](const auto& c) { return island(bodies_[c.a].per_kilo > 0 ? c.a : c.b); };
    names_.clear();
    for (const std::uint32_t i : awake_) {
        names_.push_back(island(i));
    }
    std::ranges::sort(names_);
    names_.erase(std::ranges::unique(names_).begin(), names_.end());
    rank_.resize(bodies_.size());
    for (std::uint32_t k = 0; k < names_.size(); ++k) {
        rank_[names_[k]] = k;
    }
    const auto sort_in = [&](std::vector<std::uint32_t>& into, std::size_t count, const auto& island_of, const auto& wanted) {
        const auto name = [&](std::uint32_t i) { return rank_[island_of(i)]; };
        place_.assign(names_.size() + 1, 0);
        for (std::uint32_t i = 0; i < count; ++i) {
            if (wanted(i)) {
                ++place_[name(i) + 1];
            }
        }
        std::partial_sum(place_.begin(), place_.end(), place_.begin());
        into.resize(place_.back());
        for (std::uint32_t i = 0; i < count; ++i) {
            if (wanted(i)) {
                into[place_[name(i)]++] = i;
            }
        }
    };
    sort_in(moving_, awake_.size(), [&](std::uint32_t k) { return island(awake_[k]); }, [](std::uint32_t) { return true; });
    std::ranges::transform(moving_, moving_.begin(), [&](std::uint32_t k) { return awake_[k]; });
    sort_in(order_, contacts_.size(), [&](std::uint32_t i) { return of(contacts_[i]); }, [&](std::uint32_t i) { return active(contacts_[i].a) || active(contacts_[i].b); });
    sort_in(joint_order_, joints_.size(), [&](std::uint32_t i) { return of(joints_[i]); }, [&](std::uint32_t i) { return joints_[i].alive && (active(joints_[i].a) || active(joints_[i].b)); });
    batches_.clear();
    std::uint32_t contact = 0, joint = 0;
    for (std::uint32_t body = 0; body < moving_.size();) {
        Batch batch{body, body, contact, contact, joint, joint};
        while (body < moving_.size() && (body - batch.body) + (contact - batch.contact) + (joint - batch.joint) < kEnough) {
            const std::uint32_t name = island(moving_[body]);
            const bool has_joints = joint < joint_order_.size() && of(joints_[joint_order_[joint]]) == name;
            if (body > batch.body && has_joints != (batch.joint_end > batch.joint)) {
                break;  // the two kinds are cut into different numbers of parts
            }
            for (; body < moving_.size() && island(moving_[body]) == name; ++body) {
            }
            for (; contact < order_.size() && of(contacts_[order_[contact]]) == name; ++contact) {
            }
            for (; joint < joint_order_.size() && of(joints_[joint_order_[joint]]) == name; ++joint) {
            }
            batch.joint_end = joint;
        }
        batch.body_end = body, batch.contact_end = contact;
        batches_.push_back(batch);
    }
}

// What bounces gets back a part of the speed it came with, once all else is settled.
void World::bounce(Contact& c) {
    for (int i = 0; c.bounce > 0 && i < c.count; ++i) {
        Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        if (p.coming > -kBounceFrom || p.most_push == 0) {
            continue;
        }
        Body &a = bodies_[c.a], &b = bodies_[c.b];
        const Vec3 ra = p.arm_a, rb = p.arm_b;
        const float speed = dot(b.velocity + cross(b.spin, rb) - a.velocity - cross(a.spin, ra), c.away);
        // Of several that meet at once each changes the speed of the others, and what makes up for that came from nowhere. So no point throws back with more
        // than its share of what it took to stop them (Poisson's law): for two that meet alone that is the same.
        const float stops = p.per_push * std::max(0.0f, -speed), most = stops + c.bounce * (std::max(0.0f, dot(p.given, c.away)) + stops);
        const float by = std::min(std::max(0.0f, p.push - p.per_push * (speed + c.bounce * p.coming)) - p.push, most);
        const Vec3 push = c.away * by;  // not kept for the next step, which would begin with a blow: what bounces has gone by then
        p.given = p.given + push;
        change(a, push * -1, cross(ra, push) * -1);
        change(b, push, cross(rb, push));
    }
}

void World::solve_batch(const Batch& batch, float seconds) {
    const bool joined = batch.joint_end > batch.joint;
    const int parts = parts_of(joined);
    const float part = seconds / static_cast<float>(parts);
    const std::span bodies = std::span(moving_).subspan(batch.body, batch.body_end - batch.body);
    const auto each = [&](auto&& action) {
        for (std::uint32_t k = batch.contact; k < batch.contact_end; ++k) {
            action(contacts_[order_[k]]);
        }
    };
    const auto each_joint = [&](auto&& action) {
        for (std::uint32_t k = batch.joint; k < batch.joint_end; ++k) {
            action(joints_[joint_order_[k]]);
        }
    };
    const Going softly = going(part, true), firmly = going(part, false);
    each([&](Contact& c) { begin(c, part); });
    each_joint([&](Joint& j) { last_for(j, part), get_ready(j); });
    for (int i = 0; i < parts; ++i) {
        for (const std::uint32_t k : bodies) {
            Body& b = bodies_[k];
            b.velocity = b.velocity + (rules_.gravity + b.lift) * part;
            b.spin = b.spin + b.twist * part;
        }
        // Joints first, so that contacts have the last word: better a joint that gives a little than a body in the wall.
        each_joint([&](Joint& j) { push_again(j); });
        each([&](Contact& c) { push_again(c); });
        // A body's own limbs must not pry its joints open, so the joints have the last word over those.
        if (joined) {
            each([&](Contact& c) { if (one_family(c.a, c.b)) { solve(c, softly); } });
            each_joint([&](Joint& j) { solve_joint(j, softly); });
        }
        each([&](Contact& c) { if (!joined || !one_family(c.a, c.b)) { solve(c, softly); } });
        for (const std::uint32_t k : bodies) {
            turn_on(bodies_[k], part);
        }
        each_joint([&](Joint& j) {
            get_ready(j);  // the bodies have just turned, and will not again until the next time round
            solve_joint(j, firmly);
            add_up(j, part);
        });
        each([&](Contact& c) {
            find_arms(c);      // for the same reason
            solve(c, firmly);  // takes back the speed that only served to move bodies out of each other
        });
    }
    each([&](Contact& c) { bounce(c); });
}

void World::begin_step(Body& b) {
    b.moved = {}, b.turned = {}, b.slowed = false;
    b.came = b.velocity, b.came_spin = b.spin;
    for (const std::uint32_t limb : b.limbs) {
        bodies_[limb].moved = {};
    }
}

void World::step(float seconds, Jobs* jobs) {
    wake_stirred();
    wake_joined();
    std::swap(hits_, new_hits_);
    new_hits_.clear();
    for (const std::uint32_t i : awake_) {  // somebody may have pushed them since the last step
        follow(bodies_[i]);
    }
    find_contacts(seconds, jobs);
    forget_stirred();
    for (const std::vector<std::uint32_t>* some : {&moving_, &awake_}) {  // who moved in the last step, and who will in this one
        for (const std::uint32_t i : *some) {
            begin_step(bodies_[i]);
        }
    }
    find_islands();
    find_loads();
    take_up();
    share_out(jobs, batches_.size(), 1, [&](std::size_t k) { solve_batch(batches_[k], seconds); });
    put_down();
    wake_struck();
    break_joints(seconds);
    slowed_ = 0;
    for (const std::uint32_t i : moving_) {
        follow(bodies_[i]);
        slowed_ += bodies_[i].slowed ? 1 : 0;
    }
    stop_at_walls();
    fall_asleep(seconds);
    note_places();
}

}  // namespace engine::rigid
