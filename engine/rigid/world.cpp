#include "engine/rigid/world.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <utility>

namespace engine::rigid {

namespace {

constexpr float kSink = 0.0025f;       // metres that bodies may lie in each other: so that a point that carries does not come and go
constexpr float kLook = 0.02f;         // a gap up to which points are kept ready
constexpr float kPushOut = 3.0f;       // metres a second, at most, with which bodies leave each other
constexpr float kBounceFrom = 1.0f;    // slower than that nothing bounces, or it would never lie still
constexpr float kStill = 0.05f;        // metres a second at the farthest corner
constexpr float kStillFor = 0.5f;      // seconds
constexpr std::uint32_t kEnough = 64;  // bodies and contacts that are worth asking a thread for

float length(Vec3 v) { return std::sqrt(dot(v, v)); }

// A point that is too deep is moved out like a strongly damped spring, not at one blow: a blow would throw the upper bodies of a
// tower into the air. (Catto, "Soft Constraints", GDC 2011; the numbers are those of Box2D 3.)
struct Soft {
    float rate, share, slack;
};
Soft soft(float part) {
    const float hertz = std::min(30.0f, 0.25f / part), damping = 10;
    const float omega = 2 * std::numbers::pi_v<float> * hertz, a1 = 2 * damping + part * omega, a2 = part * omega * a1, a3 = 1 / (1 + a2);
    return {omega / a1, a2 * a3, a3};
}

// Calls work(i) for each i below count, `at_once` of them for each time that a thread asks for more.
template <typename Work>
void share_out(Jobs* jobs, std::size_t count, std::size_t at_once, const Work& work) {
    const auto some = [&](std::size_t k) {
        for (std::size_t i = k * at_once; i < std::min(count, (k + 1) * at_once); ++i) {
            work(i);
        }
    };
    const std::size_t many = (count + at_once - 1) / at_once;
    if (jobs != nullptr && many > 1) {
        jobs->for_each(many, some);
    } else {
        for (std::size_t k = 0; k < many; ++k) {
            some(k);
        }
    }
}

}  // namespace

// Built into its callers by force: as a call of its own it made the whole step a third slower.
// What never moves is not written at all: bodies of several islands lie on the same ground, and several threads read it.
[[gnu::always_inline]] inline void World::change(Body& b, Vec3 push, Vec3 turning) {
    if (b.per_kilo > 0) {
        b.velocity = b.velocity + push * b.per_kilo;
        b.spin = b.spin + b.loose * turning;
    }
}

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
    b.friction = s.friction, b.bounce = s.bounce, b.rolling = s.solid.shape == Shape::ball ? s.rolling * s.solid.half.x : 0;
    const Vec3 h = s.solid.half;
    if (s.solid.shape == Shape::ball) {
        b.reach = h.x;
        const float mass = s.density * 4 / 3 * std::numbers::pi_v<float> * h.x * h.x * h.x, heavy = 0.4f * mass * h.x * h.x;
        b.heavy = {heavy, heavy, heavy};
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
    bodies_[id.slot].alive = false;
    ++bodies_[id.slot].round;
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
    Body& b = bodies_[id.slot];
    b.velocity = b.velocity + push * b.per_kilo;
    b.spin = b.spin + b.loose * cross(from_middle, push);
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

void World::find_contacts(float seconds, Jobs* jobs) {
    bounds_.clear();
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        if (!b.alive) {
            continue;
        }
        const bool active = b.per_kilo > 0 && !b.asleep;
        Vec3 wide{b.reach, b.reach, b.reach};
        if (b.solid.shape == Shape::box) {
            const Mat3 r = matrix(b.where.turn);
            const auto across = [&](Vec3 row) { return std::abs(row.x) * b.solid.half.x + std::abs(row.y) * b.solid.half.y + std::abs(row.z) * b.solid.half.z; };
            wide = {across(r.row[0]), across(r.row[1]), across(r.row[2])};
        }
        // Also what it will reach within this step: a fast body must not be on the other side of a wall before anybody looks.
        const float ahead = active ? kLook + (length(b.velocity) + length(rules_.gravity) * seconds + length(b.spin) * b.reach) * seconds : 0;
        const Vec3 all = wide + Vec3{ahead, ahead, ahead};
        const auto low = [](double at, float by) { return at - static_cast<double>(by); };
        bounds_.push_back({low(b.where.at.x, all.x), low(b.where.at.x, -all.x), low(b.where.at.y, all.y), low(b.where.at.y, -all.y), low(b.where.at.z, all.z), low(b.where.at.z, -all.z), i, active});
    }
    std::ranges::sort(bounds_, [](const Bound& a, const Bound& b) { return a.x0 != b.x0 ? a.x0 < b.x0 : a.body < b.body; });
    pairs_.clear();
    for (std::size_t i = 0; i < bounds_.size(); ++i) {
        const Bound& a = bounds_[i];
        for (std::size_t j = i + 1; j < bounds_.size() && bounds_[j].x0 <= a.x1; ++j) {
            const Bound& b = bounds_[j];
            if ((a.active || b.active) && a.y0 <= b.y1 && b.y0 <= a.y1 && a.z0 <= b.z1 && b.z0 <= a.z1) {
                pairs_.push_back(static_cast<std::uint64_t>(std::min(a.body, b.body)) << 32 | std::max(a.body, b.body));
            }
        }
    }
    std::ranges::sort(pairs_);  // in one order, whatever the sorting along x did: the solver's result depends on it

    std::swap(contacts_, before_);
    contacts_.clear(), last_.clear();
    const auto key = [](const Contact& c) { return static_cast<std::uint64_t>(c.a) << 32 | c.b; };
    const auto active = [&](std::uint32_t i) { return bodies_[i].per_kilo > 0 && !bodies_[i].asleep; };
    auto old = before_.cbegin();
    // Both lists are in order. Pairs that sleep are not looked at, but keep their contact for the day they wake up.
    const auto keep_sleeping = [&](std::uint64_t until) {
        for (; old != before_.cend() && key(*old) < until; ++old) {
            if (!active(old->a) && !active(old->b)) {
                contacts_.push_back(*old);
                last_.push_back(&*old);
            }
        }
    };
    for (const std::uint64_t pair : pairs_) {
        keep_sleeping(pair);
        Contact& c = contacts_.emplace_back();
        c.a = static_cast<std::uint32_t>(pair >> 32), c.b = static_cast<std::uint32_t>(pair);
        last_.push_back(old != before_.cend() && key(*old) == pair ? &*old++ : nullptr);
    }
    keep_sleeping(UINT64_MAX);
    share_out(jobs, contacts_.size(), 32, [&](std::size_t k) {
        Contact& c = contacts_[k];
        const Contact* const last = last_[k];
        const Body &a = bodies_[c.a], &b = bodies_[c.b];
        if (c.count > 0) {
            return;  // it sleeps
        }
        const float nearing = length(b.velocity - a.velocity) + length(rules_.gravity) * seconds + length(a.spin) * a.reach + length(b.spin) * b.reach;
        const Touch t = touch(a.solid, a.where.turn, b.solid, b.where.turn, b.where.at - a.where.at, kLook + nearing * seconds);
        c.away = t.away;
        c.count = t.count;
        c.friction = std::sqrt(a.friction * b.friction);
        c.bounce = std::max(a.bounce, b.bounce);
        c.rolling = std::max(a.rolling, b.rolling);
        for (int i = 0; i < t.count; ++i) {
            const TouchPoint& from = t.point[static_cast<std::size_t>(i)];
            Contact::Point& p = c.point[static_cast<std::size_t>(i)];
            p.on_a = from.on_a, p.on_b = from.on_b, p.gap = from.gap, p.name = from.name;
            for (int m = 0; last != nullptr && m < last->count; ++m) {
                if (const Contact::Point& was = last->point[static_cast<std::size_t>(m)]; was.name == p.name) {
                    p.push = was.push;
                    p.rub = was.rub - c.away * dot(was.rub, c.away);
                }
            }
        }
    });
    std::erase_if(contacts_, [](const Contact& c) { return c.count == 0; });

    // Who is touched by something awake wakes up, with its whole group.
    for (const Contact& c : contacts_) {
        for (const auto& [one, other] : {std::pair{c.a, c.b}, std::pair{c.b, c.a}}) {
            if (bodies_[one].asleep && active(other) && std::ranges::any_of(c.point.begin(), c.point.begin() + c.count, [](const Contact::Point& p) { return p.gap < 0 || p.push > 0; })) {
                wake_group(one);
            }
        }
    }
}

// From the middle of a body to a point where it touches, after it has turned within the step. A ball turns under its point.
Vec3 World::arm(const Body& b, Vec3 point) { return b.solid.shape == Shape::ball ? point : engine::turned(b.turned, point); }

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
    const Soft spring = soft(part);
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
            const Vec3 h = body.solid.half;
            return body.solid.shape == Shape::ball ? h.x : std::min({h.x, h.y, h.z});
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
            slab(start.x, way.x, wall.solid.half.x), slab(start.y, way.y, wall.solid.half.y), slab(start.z, way.z, wall.solid.half.z);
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

// Bodies that touch, directly or through others, are one island (union-find), named after its lowest slot. What never moves joins nobody.
void World::find_islands() {
    root_.resize(bodies_.size());
    std::iota(root_.begin(), root_.end(), 0u);
    for (const Contact& c : contacts_) {
        if (bodies_[c.a].per_kilo > 0 && bodies_[c.b].per_kilo > 0) {
            const std::uint32_t a = island(c.a), b = island(c.b);
            root_[std::max(a, b)] = std::min(a, b);
        }
    }
    // The bodies and contacts that are awake, island by island; within one as they were.
    const auto active = [&](std::uint32_t i) { return bodies_[i].per_kilo > 0 && !bodies_[i].asleep; };
    const auto of = [&](const Contact& c) { return island(bodies_[c.a].per_kilo > 0 ? c.a : c.b); };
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
    batches_.clear();
    std::uint32_t contact = 0;
    for (std::uint32_t body = 0; body < moving_.size();) {
        Batch batch{body, body, contact, contact};
        while (body < moving_.size() && (body - batch.body) + (contact - batch.contact) < kEnough) {
            const std::uint32_t name = island(moving_[body]);
            for (; body < moving_.size() && island(moving_[body]) == name; ++body) {
            }
            for (; contact < order_.size() && of(contacts_[order_[contact]]) == name; ++contact) {
            }
        }
        batch.body_end = body, batch.contact_end = contact;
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
    each([&](Contact& c) { begin(c); });
    for (int i = 0; i < rules_.parts; ++i) {
        for (const std::uint32_t k : bodies) {
            bodies_[k].velocity = bodies_[k].velocity + rules_.gravity * part;
        }
        each([&](Contact& c) { push_again(c); });
        each([&](Contact& c) { solve(c, part, true); });
        for (const std::uint32_t k : bodies) {
            turn_on(bodies_[k], part);
        }
        each([&](Contact& c) { solve(c, part, false); });  // takes back the speed that only served to move bodies out of each other
    }
    each([&](Contact& c) { bounce(c); });
}

void World::step(float seconds, Jobs* jobs) {
    find_contacts(seconds, jobs);
    for (Body& b : bodies_) {
        b.moved = {}, b.turned = {};
    }
    find_islands();
    const float part = seconds / static_cast<float>(rules_.parts);
    share_out(jobs, batches_.size(), 1, [&](std::size_t k) { solve_batch(batches_[k], part); });
    stop_at_walls();
    fall_asleep(seconds);
}

}  // namespace engine::rigid
