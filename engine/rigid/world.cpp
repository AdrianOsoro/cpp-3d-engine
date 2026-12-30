#include "engine/rigid/world.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <utility>

#include "engine/rigid/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr float kSink = 0.0025f;       // metres that bodies may lie in each other: so that a point that carries does not come and go
constexpr float kPushOut = 3.0f;       // metres a second, at most, with which bodies leave each other
constexpr float kBounceFrom = 1.0f;    // slower than that nothing bounces, or it would never lie still
constexpr float kStill = 0.05f;        // metres a second at the farthest corner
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

BodyId World::add(const Setup& s) {
    std::uint32_t slot = static_cast<std::uint32_t>(bodies_.size());
    if (free_.empty()) {
        bodies_.emplace_back();
    } else {
        slot = free_.back();
        free_.pop_back();
    }
    Body& b = bodies_[slot];
    const std::uint32_t round = b.round;
    b = Body{};
    b.round = round;
    b.alive = true;
    b.where = {s.where.at, evened(s.where.turn)};
    b.velocity = s.velocity, b.spin = s.spin;
    b.solid = s.solid;
    b.friction = s.friction, b.bounce = s.bounce, b.rolling = s.solid.shape == Shape::box ? 0 : s.rolling * s.solid.half.x;
    const Vec3 h = s.solid.half;
    if (s.ground) {
        b.ground = s.ground;
        b.solid = {.half = (s.ground->high() - s.ground->low()) * 0.5f};
        b.rolling = 0;
    } else if (s.solid.shape == Shape::ball) {
        b.reach = h.x;
        const float mass = s.density * 4 / 3 * std::numbers::pi_v<float> * h.x * h.x * h.x, heavy = 0.4f * mass * h.x * h.x;
        b.heavy = {heavy, heavy, heavy};
        b.per_kilo = mass > 0 ? 1 / mass : 0;
    } else if (s.solid.shape == Shape::capsule) {  // a cylinder, and a ball that is cut in half for its ends
        b.reach = h.x + h.y;
        const float rr = h.x * h.x, middle = s.density * 2 * std::numbers::pi_v<float> * rr * h.y, ends = s.density * 4 / 3 * std::numbers::pi_v<float> * rr * h.x, mass = middle + ends;
        const float tumble = middle * (rr / 4 + h.y * h.y / 3) + ends * (0.4f * rr + h.y * h.y + 0.75f * h.x * h.y), roll = middle * rr / 2 + ends * 0.4f * rr;
        b.heavy = {tumble, roll, tumble};
        b.per_kilo = mass > 0 ? 1 / mass : 0;
    } else {
        b.reach = length(h);
        const float mass = s.density * 8 * h.x * h.y * h.z;
        b.heavy = Vec3{h.y * h.y + h.z * h.z, h.x * h.x + h.z * h.z, h.x * h.x + h.y * h.y} * (mass / 3);
        b.per_kilo = mass > 0 ? 1 / mass : 0;
    }
    if (b.per_kilo == 0) {
        b.velocity = {}, b.spin = {};
    }
    set_loose(b);
    ++alive_;
    return {slot, round};
}

bool World::remove(BodyId id) {
    if (!alive(id)) {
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
    bodies_[id.slot].alive = false;
    ++bodies_[id.slot].round;
    bodies_[id.slot].ground.reset();
    free_.push_back(id.slot);
    --alive_;
    return true;
}

Vec3 World::angular_momentum(BodyId id) const {
    const Body& b = bodies_[id.slot];
    const Vec3 own = engine::turned(back(b.where.turn), b.spin);
    return engine::turned(b.where.turn, {own.x * b.heavy.x, own.y * b.heavy.y, own.z * b.heavy.z});
}

void World::push(BodyId id, Vec3 push, Vec3 from_middle) {
    wake(id);
    bear(id, push, from_middle);
}
void World::push_and_turn(BodyId id, Vec3 push, Vec3 turning) {
    wake(id);
    change(bodies_[id.slot], push, turning);
}
void World::bear(BodyId id, Vec3 push, Vec3 from_middle) {
    Body& b = bodies_[id.slot];
    if (!b.asleep) {
        b.velocity = b.velocity + push * b.per_kilo;
        b.spin = b.spin + b.loose * cross(from_middle, push);
    }
}

void World::wake(BodyId id) {
    wake_group(id.slot);
    bodies_[id.slot].still = 0;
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

void World::begin(Contact& c) {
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
        p.most_push = 0;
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

// The last safeguard for what is fast: no middle ever gets into another body. The contacts look ahead as well, but
// they think of flat surfaces and of bodies that hardly turn; a small one that hits a wall at a slant spins like a drill.
void World::stop_at_walls() {
    for (const std::uint64_t pair : pairs_) {
        const auto one = static_cast<std::uint32_t>(pair >> 32), two = static_cast<std::uint32_t>(pair);
        const auto thinnest = [](const Body& body) {
            const Vec3 h = outside(body.solid);
            return std::min({h.x, h.y, h.z});
        };
        // The wall is what does not move, or of two that fly at each other the larger one.
        const bool first_is_wall = bodies_[one].per_kilo == 0 || (bodies_[two].per_kilo > 0 && thinnest(bodies_[one]) > thinnest(bodies_[two]));
        Body& wall = bodies_[first_is_wall ? one : two];
        Body& b = bodies_[first_is_wall ? two : one];
        const float thin = thinnest(b);
        const Vec3 nearing = b.moved - wall.moved;
        if (b.per_kilo == 0 || length(nearing) < thin / 4) {
            continue;
        }
        // The way of its middle, as the wall sees it, against the wall made a little thicker.
        const Quat in = back(wall.where.turn);
        const Vec3 end = engine::turned(in, b.where.at - wall.where.at), way = engine::turned(in, nearing), start = end - way;
        // When and whether it enters the wall made thicker by `core`: 0 if it is inside already, 1 if it does not.
        const auto enters = [&](float core) {
            if (wall.ground) {
                return wall.ground->stops(start, way, core);
            }
            float enter = 0, leave = 1;
            if (wall.solid.shape == Shape::ball) {
                const float far = wall.solid.half.x + core, aa = dot(way, way), half_b = dot(start, way), cc = dot(start, start) - far * far;
                const float under = half_b * half_b - aa * cc;
                return cc <= 0 ? 0.0f : under < 0 || half_b > 0 ? 1.0f : std::min(1.0f, (-half_b - std::sqrt(under)) / aa);
            }
            const auto slab = [&](float from, float by, float half) {
                half += core;
                if (std::abs(by) < 1e-9f) {
                    leave = std::abs(from) > half ? -1 : leave;
                    return;
                }
                const float t0 = (-half - from) / by, t1 = (half - from) / by;
                enter = std::max(enter, std::min(t0, t1)), leave = std::min(leave, std::max(t0, t1));
            };
            const Vec3 size = outside(wall.solid);
            slab(start.x, way.x, size.x), slab(start.y, way.y, size.y), slab(start.z, way.z, size.z);
            return enter < leave ? enter : 1.0f;
        };
        float enter = enters(thin / 4);
        if (enter == 0) {
            const float at_wall = enters(0);  // so close already: half of what is left, so that it never gets there
            enter = at_wall < 1 ? at_wall / 2 : 1;
        }
        if (enter > 0 && enter < 1) {
            for (Body* const body : {&b, &wall}) {  // both back to where they met; what never moves has moved by nothing
                const Vec3 too_far = body->moved * (1 - enter);
                body->where.at = body->where.at + (Vec3{} - too_far);
                body->moved = body->moved - too_far;
            }
        }
    }
}

std::uint32_t World::island(std::uint32_t slot) {
    while (root_[slot] != slot) {
        slot = root_[slot] = root_[root_[slot]];
    }
    return slot;
}

// Bodies that touch or are joined, directly or through others, are one island (union-find), named after its lowest slot. What never moves joins nobody.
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
    // The bodies and contacts that are awake, island by island; within one as they were.
    const auto active = [&](std::uint32_t i) { return bodies_[i].per_kilo > 0 && !bodies_[i].asleep; };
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
    sort_in(moving_, bodies_.size(), [&](std::uint32_t i) { return island(i); }, [&](std::uint32_t i) { return bodies_[i].alive && active(i); });
    sort_in(order_, contacts_.size(), [&](std::uint32_t i) { return of(contacts_[i]); }, [&](std::uint32_t i) { return active(contacts_[i].a) || active(contacts_[i].b); });
    sort_in(joint_order_, joints_.size(), [&](std::uint32_t i) { return of(joints_[i]); }, [&](std::uint32_t i) { return joints_[i].alive && (active(joints_[i].a) || active(joints_[i].b)); });
    batches_.clear();
    std::uint32_t contact = 0, joint = 0;
    for (std::uint32_t body = 0; body < moving_.size();) {
        Batch batch{body, body, contact, contact, joint, joint};
        while (body < moving_.size() && (body - batch.body) + (contact - batch.contact) + (joint - batch.joint) < kEnough) {
            const std::uint32_t name = island(moving_[body]);
            for (; body < moving_.size() && island(moving_[body]) == name; ++body) {
            }
            for (; contact < order_.size() && of(contacts_[order_[contact]]) == name; ++contact) {
            }
            for (; joint < joint_order_.size() && of(joints_[joint_order_[joint]]) == name; ++joint) {
            }
        }
        batch.body_end = body, batch.contact_end = contact, batch.joint_end = joint;
        batches_.push_back(batch);
    }
}

void World::fall_asleep(float seconds) {
    restless_.assign(bodies_.size(), 0);
    for (const std::uint32_t i : moving_) {
        Body& b = bodies_[i];
        const bool quiet = length(b.velocity) + length(b.spin) * b.reach < kStill;
        b.still = quiet ? b.still + seconds : 0;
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
        change(a, push * -1, cross(ra, push) * -1);
        change(b, push, cross(rb, push));
    }
}

void World::solve_batch(const Batch& batch, float part) {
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
    each([&](Contact& c) { begin(c); });
    for (int i = 0; i < rules_.parts; ++i) {
        for (const std::uint32_t k : bodies) {
            Body& b = bodies_[k];
            b.velocity = b.velocity + (rules_.gravity + b.lift) * part;
            b.spin = b.spin + b.twist * part;
        }
        // Joints first, so that contacts have the last word: better a joint that gives a little than a body in the wall.
        each_joint([&](Joint& j) { push_again(j); });
        each([&](Contact& c) { push_again(c); });
        each_joint([&](Joint& j) { solve_joint(j, part, true); });
        each([&](Contact& c) { solve(c, part, true); });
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
    find_contacts(seconds, jobs);
    for (Body& b : bodies_) {
        b.moved = {}, b.turned = {};
    }
    find_islands();
    take_up();
    const float part = seconds / static_cast<float>(rules_.parts);
    share_out(jobs, batches_.size(), 1, [&](std::size_t k) { solve_batch(batches_[k], part); });
    put_down();
    break_joints(seconds);
    stop_at_walls();
    fall_asleep(seconds);
}

}  // namespace engine::rigid
