#include "engine/rigid/world.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <utility>

#include "engine/rigid/weight.hpp"
#include "engine/rigid/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr float kSink = 0.0025f;       // metres that bodies may lie in each other: so that a point that carries does not come and go
constexpr float kPushOut = 3.0f;       // metres a second, at most, with which bodies leave each other
constexpr float kBounceFrom = 1.0f;    // slower than that nothing bounces, or it would never lie still
constexpr float kStill = 0.05f;        // metres a second at the farthest corner
constexpr float kTrembles = 0.01f;     // metres: a jointed body that stays within that is still as well, however fast
constexpr float kStillFor = 0.5f;      // seconds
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
    }
    set_loose(b);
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
    std::vector<std::uint32_t> all = std::move(bodies_[id.slot].limbs);
    all.push_back(id.slot);
    for (const std::uint32_t slot : all) {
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

void World::push(BodyId id, Vec3 push, Vec3 from_middle) {
    wake(id);
    note(id, push, cross(from_middle, push));
    bear(id, push, from_middle);
}
void World::note(BodyId id, Vec3 push, Vec3 turning) {
    if (bodies_[id.slot].lead != id.slot) {
        new_hits_.push_back({id, push, turning});
    }
}
void World::push_and_turn(BodyId id, Vec3 push, Vec3 turning) {
    wake(id);
    note(id, push, turning);
    change(bodies_[bodies_[id.slot].lead], push, turning + cross(from_lead(id), push));
}
void World::bear(BodyId id, Vec3 push, Vec3 from_middle) {
    Body& b = bodies_[bodies_[id.slot].lead];
    if (!b.asleep) {
        b.velocity = b.velocity + push * b.per_kilo;
        b.spin = b.spin + b.loose * cross(from_middle + from_lead(id), push);
    }
}

void World::wake(BodyId id) {
    const std::uint32_t slot = bodies_[id.slot].lead;
    wake_group(slot);
    bodies_[slot].still = 0;
}

void World::go_on(BodyId id, float seconds) {
    Body& b = bodies_[bodies_[id.slot].lead];
    if (b.per_kilo > 0) {
        wake(id);
        b.velocity = b.came + rules_.gravity * seconds, b.spin = b.came_spin;
    }
}

void World::take_back(const Contact& c, BodyId from) {
    Body& b = bodies_[bodies_[from.slot].lead];
    const bool first = c.a == bodies_[from.slot].lead;
    for (int i = 0; i < c.count && !b.asleep; ++i) {
        const Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        const Vec3 push = first ? p.given : p.given * -1;
        change(b, push, cross(arm(b, first ? p.on_a : p.on_b), push));
    }
}

void World::wake_group(std::uint32_t slot) {
    if (!bodies_[slot].asleep) {
        return;
    }
    const std::uint32_t group = bodies_[slot].group;
    for (Body& b : bodies_) {
        if (b.alive && b.asleep && b.group == group) {
            b.asleep = false;
            b.still = 0;
        }
    }
}

std::size_t World::awake() const {
    return static_cast<std::size_t>(std::ranges::count_if(bodies_, [](const Body& b) { return b.alive && b.per_kilo > 0 && !b.asleep; }));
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

void World::begin(Contact& c, float part) {
    c.part = part;
    const Body &a = bodies_[c.a], &b = bodies_[c.b];
    const auto gives = [&](const Contact::Point& p, Vec3 way) {
        const Vec3 ta = cross(p.on_a, way), tb = cross(p.on_b, way);
        return a.per_kilo + b.per_kilo + dot(ta, a.loose * ta) + dot(tb, b.loose * tb);
    };
    const Vec3 side = unit(std::abs(c.away.x) < 0.6f ? cross(c.away, {1, 0, 0}) : cross(c.away, {0, 1, 0})), other = cross(c.away, side);
    for (int i = 0; i < c.count; ++i) {
        Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        p.per_push = 1 / gives(p, c.away);
        p.per_rub = 1 / std::max(gives(p, side), gives(p, other));  // the heavier way for both: a little slower, never too much
        p.rest = p.gap - dot(p.on_b - p.on_a, c.away);
        p.coming = dot(b.velocity + cross(b.spin, p.on_b) - a.velocity - cross(a.spin, p.on_a), c.away);
        p.most_push = 0, p.given = {};
    }
}

void World::push_again(Contact& c) {
    Body &a = bodies_[c.a], &b = bodies_[c.b];
    for (int i = 0; i < c.count; ++i) {
        const Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        const Vec3 push = c.away * p.push + p.rub, ra = arm(a, p.on_a), rb = arm(b, p.on_b);
        change(a, push * -1, cross(ra, push) * -1);
        change(b, push, cross(rb, push));
    }
}

void World::solve(Contact& c, float part, bool is_soft) {
    Body &a = bodies_[c.a], &b = bodies_[c.b];
    const Soft spring = soft(std::min(30.0f, 0.25f / part), 10, part);  // the numbers are those of Box2D 3
    const auto apply = [&](Vec3 ra, Vec3 rb, Vec3 push) {
        change(a, push * -1, cross(ra, push) * -1);
        change(b, push, cross(rb, push));
    };
    // All points of a contact look at the same speeds and push at once. One after another, the first corner always gets the most, and a
    // straight tower creeps 8 mm to the side while it settles; so it stays where it is. Each takes only a share of its push, or
    // together they would push too much: below 2 / count it can never build up.
    const float each = c.count == 1 ? 1.0f : c.count == 2 ? 0.7f : 0.45f;
    Vec3 all, turn_a, turn_b;
    for (int i = 0; i < c.count; ++i) {
        Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        const Vec3 ra = arm(a, p.on_a), rb = arm(b, p.on_b);
        const float gap = p.rest + dot(b.moved - a.moved + rb - ra, c.away);
        float wanted = 0, share = 1, slack = 0;
        if (gap > 0) {
            wanted = gap / part;  // it may still come nearer by just that much: so a fast body stops at the wall, not behind it
        } else if (is_soft) {
            wanted = std::max(spring.rate * std::min(0.0f, gap + kSink), -kPushOut);
            share = spring.share, slack = spring.slack;
        }
        const float speed = dot(b.velocity + cross(b.spin, rb) - a.velocity - cross(a.spin, ra), c.away);
        const float now = std::max(0.0f, p.push - each * (p.per_push * share * (speed + wanted) + slack * p.push)), by = now - p.push;
        p.push = now;
        p.most_push = std::max(p.most_push, now);
        const Vec3 push = c.away * by;
        all = all + push, turn_a = turn_a + cross(ra, push), turn_b = turn_b + cross(rb, push);
    }
    change(a, all * -1, turn_a * -1);
    change(b, all, turn_b);
    for (int i = 0; i < c.count; ++i) {
        Contact::Point& p = c.point[static_cast<std::size_t>(i)];
        const Vec3 ra = arm(a, p.on_a), rb = arm(b, p.on_b);
        const Vec3 speed = b.velocity + cross(b.spin, rb) - a.velocity - cross(a.spin, ra);
        Vec3 rub = p.rub - (speed - c.away * dot(speed, c.away)) * p.per_rub;
        const float most = c.friction * p.push, is = length(rub);
        if (is > most) {
            rub = rub * (is > 0 ? most / is : 0);
        }
        const Vec3 by = rub - p.rub;
        p.rub = rub;
        apply(ra, rb, by);
        p.given = is_soft ? p.given : p.given + c.away * p.push + rub;
    }
    if (c.rolling > 0 && !is_soft) {  // a ball: what turns against each other is slowed, at most until it stands
        const Vec3 turns = b.spin - a.spin;
        const float is = length(turns), most = c.rolling * c.point[0].push;
        if (is > 0) {
            const Vec3 about = turns * (1 / is);
            const float stops = is / dot(about, a.loose * about + b.loose * about);
            const Vec3 by = about * std::min(most, stops);
            change(a, {}, by);
            change(b, {}, by * -1);
        }
    }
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
    // Not more than an eighth of a round at once: beyond that no one could say where a corner has been.
    const float most = std::numbers::pi_v<float> / 4 / part, fast = length(b.spin);
    b.spin = fast > most ? b.spin * (most / fast) : b.spin;
    const Quat was = b.where.turn;
    Vec3 spin = b.spin;
    if (b.solid.shape == Shape::ball) {
        b.where.turn = turn(was, spin, part);
    } else {
        const Vec3 m = momentum(was, spin);
        spin = spin_of(turn(was, spin, part / 2), m);
        b.where.turn = turn(was, spin, part);
        b.spin = spin_of(b.where.turn, m);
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
    const auto sort_in = [&](std::vector<std::uint32_t>& into, std::size_t count, const auto& name, const auto& wanted) {
        place_.assign(bodies_.size() + 1, 0);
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
    sort_in(moving_, bodies_.size(), [&](std::uint32_t i) { return island(i); }, [&](std::uint32_t i) { return bodies_[i].alive && bodies_[i].lead == i && active(i); });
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

void World::fall_asleep(float seconds) {
    restless_.assign(bodies_.size(), 0);
    for (const std::uint32_t i : moving_) {
        Body& b = bodies_[i];
        // Slow, or going nowhere: where a joint wants one thing and an edge another, a hand may tremble for ever.
        const bool slow = length(b.velocity) + length(b.spin) * b.reach < kStill;
        const bool jointed = b.family != UINT32_MAX;
        const float turned = !jointed ? 0 : 2 * std::acos(std::min(std::abs((back(b.rests.turn) * b.where.turn).w), 1.0f));
        if (slow || (jointed && length(b.where.at - b.rests.at) + turned * b.reach < kTrembles)) {
            b.still += seconds;
        } else {
            b.still = 0, b.rests = b.where;
        }
        if (b.still < kStillFor) {
            restless_[island(i)] = 1;
        }
    }
    const std::uint32_t first = next_group_;
    for (const std::uint32_t i : moving_) {
        if (const std::uint32_t root = island(i); restless_[root] == 0) {
            Body& b = bodies_[i];
            b.asleep = true;
            b.velocity = {}, b.spin = {};
            b.group = first + root;
            next_group_ = std::max(next_group_, first + root + 1);
        }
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
        const Vec3 ra = arm(a, p.on_a), rb = arm(b, p.on_b);
        const float speed = dot(b.velocity + cross(b.spin, rb) - a.velocity - cross(a.spin, ra), c.away);
        const float now = std::max(0.0f, p.push - p.per_push * (speed + c.bounce * p.coming)), by = now - p.push;
        p.push = now;
        const Vec3 push = c.away * by;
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
    each([&](Contact& c) { begin(c, part); });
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
            each([&](Contact& c) { if (one_family(c.a, c.b)) { solve(c, part, true); } });
            each_joint([&](Joint& j) { solve_joint(j, part, true); });
        }
        each([&](Contact& c) { if (!joined || !one_family(c.a, c.b)) { solve(c, part, true); } });
        for (const std::uint32_t k : bodies) {
            turn_on(bodies_[k], part);
        }
        each_joint([&](Joint& j) { solve_joint(j, part, false); });
        each([&](Contact& c) { solve(c, part, false); });  // takes back the speed that only served to move bodies out of each other
    }
    each([&](Contact& c) { bounce(c); });
}

void World::step(float seconds, Jobs* jobs) {
    wake_joined();
    std::swap(hits_, new_hits_);
    new_hits_.clear();
    for (const Body& b : bodies_) {  // somebody may have pushed them since the last step
        if (b.alive && !b.limbs.empty() && b.per_kilo > 0 && !b.asleep) {
            follow(b);
        }
    }
    find_contacts(seconds, jobs);
    for (Body& b : bodies_) {
        b.moved = {}, b.turned = {};
        b.came = b.velocity, b.came_spin = b.spin;
    }
    find_islands();
    take_up();
    share_out(jobs, batches_.size(), 1, [&](std::size_t k) { solve_batch(batches_[k], seconds); });
    put_down();
    break_joints(seconds);
    for (const std::uint32_t i : moving_) {
        follow(bodies_[i]);
    }
    stop_at_walls();
    fall_asleep(seconds);
}

}  // namespace engine::rigid
