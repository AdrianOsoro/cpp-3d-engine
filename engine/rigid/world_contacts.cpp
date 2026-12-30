// The first half of a step: which bodies are near each other, where they touch, and with which push each point begins.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <utility>

#include "engine/rigid/on_way.hpp"
#include "engine/rigid/world.hpp"
#include "engine/rigid/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr float kLook = 0.02f;         // a gap up to which points are kept ready
constexpr float kSamePlace = 0.02f;    // metres: a point so near to where one was a step ago is that one
constexpr float kSamePush = 0.95f;     // cosine: of several directions, the one that this was a step ago

}  // namespace

// Each point begins with the push that it had a step ago, so that what rests stays at rest. It is known again by its name, or, if it has a new
// one, by its place: two boxes that lie on each other can be looked at from either side, and all names change when the other side wins.
void World::remember(Contact& c, const Contact& was) {
    std::array<bool, 4> found{}, given{};
    const auto take = [&](std::size_t i, std::size_t m) {
        const Contact::Point& q = was.point[m];
        c.point[i].push = q.push;
        c.point[i].rub = q.rub - c.away * dot(q.rub, c.away);
        found[i] = given[m] = true;
    };
    const auto now = static_cast<std::size_t>(c.count), before = static_cast<std::size_t>(was.count);
    for (std::size_t i = 0; i < now; ++i) {
        for (std::size_t m = 0; m < before && !found[i]; ++m) {
            if (was.point[m].name == c.point[i].name) {
                take(i, m);
            }
        }
    }
    for (std::size_t i = 0; i < now; ++i) {
        std::size_t nearest = before;
        float far = kSamePlace;
        for (std::size_t m = 0; m < before && !found[i]; ++m) {
            if (const float d = length(was.point[m].on_a - c.point[i].on_a); !given[m] && d < far) {
                nearest = m, far = d;
            }
        }
        if (nearest < before) {
            take(i, nearest);
        }
    }
}

World::Bound World::bound_of(std::uint32_t slot, float seconds) const {
    const Body& b = bodies_[slot];
    const bool active = b.per_kilo > 0 && !b.asleep;
    Vec3 wide{b.reach, b.reach, b.reach}, middle;
    if (b.ground || b.solid.shape == Shape::box) {
        const Mat3 r = matrix(b.where.turn);
        const auto across = [&](Vec3 row) { return std::abs(row.x) * b.solid.half.x + std::abs(row.y) * b.solid.half.y + std::abs(row.z) * b.solid.half.z; };
        wide = {across(r.row[0]), across(r.row[1]), across(r.row[2])};
        middle = b.ground ? r * ((b.ground->low() + b.ground->high()) * 0.5f) : Vec3{};
    }
    if (b.solid.shape == Shape::capsule) {
        const Vec3 line = engine::turned(b.where.turn, {0, b.solid.half.y, 0});
        const float skin = b.solid.half.x;
        wide = {std::abs(line.x) + skin, std::abs(line.y) + skin, std::abs(line.z) + skin};
    }
    // Also what it will reach within this step: a fast body must not be on the other side of a wall before anybody looks.
    const float ahead = active ? kLook + (length(b.velocity) + length(rules_.gravity) * seconds + length(b.spin) * b.reach) * seconds : 0;
    const Vec3 all = wide + Vec3{ahead, ahead, ahead};
    const Place at = b.ground ? b.where.at + middle : b.where.at;
    const auto low = [](double from, float by) { return from - static_cast<double>(by); };
    return {low(at.x, all.x), low(at.x, -all.x), low(at.y, all.y), low(at.y, -all.y), low(at.z, all.z), low(at.z, -all.z), slot, active};
}

void World::find_pairs(float seconds) {
    bounds_.clear();
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        if (bodies_[i].alive) {
            bounds_.push_back(bound_of(i, seconds));
        }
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
    if (!apart_.empty()) {
        std::erase_if(pairs_, [&](std::uint64_t pair) { return std::ranges::binary_search(apart_, pair); });
    }
    std::ranges::sort(pairs_);  // in one order, whatever the sorting along x did: the solver's result depends on it
}

// The gap up to which two bodies could close in within this step.
float World::look_ahead(const Body& a, const Body& b, float seconds) const {
    const float nearing = length(b.velocity - a.velocity) + length(rules_.gravity) * seconds + length(a.spin) * a.reach + length(b.spin) * b.reach;
    return kLook + nearing * seconds;
}

// A contact pushes as if both were endless flat walls there. That is right for two that will meet, but one that is fast is stopped by the nearest
// edge of what it would only have passed. So where they are still far apart it is looked at whether they meet at all. How they turn and fall
// within the step is not known yet, and so by that much they may miss each other and count as meeting.
bool World::flies_past(const Body& a, const Body& b, const Touch& t, float seconds) const {
    const Vec3 way = (b.velocity - a.velocity) * seconds;
    const float thin = std::min(thinnest(a.solid), thinnest(b.solid));
    if (dot(way, way) <= thin * thin || std::ranges::any_of(t.point.begin(), t.point.begin() + t.count, [&](const TouchPoint& p) { return p.gap < thin; })) {
        return false;
    }
    const float unsure = kLook + (length(rules_.gravity) * seconds + length(a.spin) * a.reach + length(b.spin) * b.reach) * seconds;
    return !touches_on_way(a.solid, a.where, b.solid, {b.where.at + way, b.where.turn}, way, unsure);
}

// Before the contacts are written down, since only this says how many a pair has.
void World::touch_grounds(float seconds, Jobs* jobs) {
    on_ground_.clear();
    for (std::size_t i = 0; i < pairs_.size(); ++i) {
        const Body &a = bodies_[pairs_[i] >> 32], &b = bodies_[static_cast<std::uint32_t>(pairs_[i])];
        if (a.ground || b.ground) {
            on_ground_.push_back(i);
        }
    }
    if (on_ground_touches_.size() < on_ground_.size()) {
        on_ground_touches_.resize(on_ground_.size());
    }
    share_out(jobs, on_ground_.size(), 16, [&](std::size_t k) {
        std::vector<Touch>& found = on_ground_touches_[k];
        found.clear();
        const std::uint64_t pair = pairs_[on_ground_[k]];
        const Body &a = bodies_[pair >> 32], &b = bodies_[static_cast<std::uint32_t>(pair)];
        const Body &land = a.ground ? a : b, &body = a.ground ? b : a;
        const Quat in = back(land.where.turn);
        land.ground->touch(body.solid, in * body.where.turn, engine::turned(in, body.where.at - land.where.at), look_ahead(a, b, seconds), found);
        for (Touch& t : found) {
            t.away = engine::turned(land.where.turn, t.away);
            for (int i = 0; i < t.count; ++i) {
                TouchPoint& p = t.point[static_cast<std::size_t>(i)];
                p.on_a = engine::turned(land.where.turn, p.on_a), p.on_b = engine::turned(land.where.turn, p.on_b);
            }
            if (!a.ground) {  // it was asked the other way round
                t.away = Vec3{} - t.away;
                for (TouchPoint& p : t.point) {
                    std::swap(p.on_a, p.on_b);
                }
            }
        }
    });
}

void World::find_contacts(float seconds, Jobs* jobs) {
    find_pairs(seconds);
    touch_grounds(seconds, jobs);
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
                last_.push_back({.sleeps = true});
            }
        }
    };
    const auto write_down = [&](Contact& c, const Touch& t) {
        c.away = t.away;
        c.count = t.count;
        for (int i = 0; i < t.count; ++i) {
            const TouchPoint& from = t.point[static_cast<std::size_t>(i)];
            Contact::Point& p = c.point[static_cast<std::size_t>(i)];
            p.on_a = from.on_a, p.on_b = from.on_b, p.gap = from.gap, p.name = from.name;
        }
    };
    std::size_t next_on_ground = 0;
    for (std::size_t i = 0; i < pairs_.size(); ++i) {
        const std::uint64_t pair = pairs_[i];
        keep_sleeping(pair);
        Last last;
        for (; old != before_.cend() && key(*old) == pair; ++old) {
            last.first = last.count == 0 ? &*old : last.first;
            ++last.count;
        }
        const auto add_one = [&]() -> Contact& {
            Contact& c = contacts_.emplace_back();
            c.a = static_cast<std::uint32_t>(pair >> 32), c.b = static_cast<std::uint32_t>(pair);
            last_.push_back(last);
            return c;
        };
        if (next_on_ground < on_ground_.size() && on_ground_[next_on_ground] == i) {
            for (const Touch& t : on_ground_touches_[next_on_ground++]) {
                write_down(add_one(), t);
            }
        } else {
            add_one();
        }
    }
    keep_sleeping(UINT64_MAX);
    share_out(jobs, contacts_.size(), 32, [&](std::size_t k) {
        Contact& c = contacts_[k];
        const Last& last = last_[k];
        const Body &a = bodies_[c.a], &b = bodies_[c.b];
        if (last.sleeps) {
            return;
        }
        if (!a.ground && !b.ground) {
            const Touch t = touch(a.solid, a.where.turn, b.solid, b.where.turn, b.where.at - a.where.at, look_ahead(a, b, seconds));
            write_down(c, t);
            if (t.count > 0 && flies_past(a, b, t, seconds)) {
                c.count = 0;
                return;
            }
        }
        c.friction = std::sqrt(a.friction * b.friction);
        c.bounce = std::max(a.bounce, b.bounce);
        c.rolling = std::max(a.rolling, b.rolling);
        for (const Contact& was : std::span(last.first, last.count)) {
            if (last.count == 1 || dot(was.away, c.away) > kSamePush) {  // else that was its other direction
                remember(c, was);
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

void World::meet(const Solid& solid, const Transform& where, float reach, std::vector<Meeting>& out) const {
    std::vector<Touch> found;
    const float around = length(outside(solid)) + reach;
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        const Vec3 offset = where.at - b.where.at;
        if (!b.alive || (!b.ground && dot(offset, offset) > (around + b.reach) * (around + b.reach))) {
            continue;
        }
        found.clear();
        if (b.ground) {
            const Quat in = back(b.where.turn);
            b.ground->touch(solid, in * where.turn, engine::turned(in, offset), reach, found);
        } else {
            found.push_back(rigid::touch(b.solid, b.where.turn, solid, where.turn, offset, reach));
        }
        for (const Touch& t : found) {
            const auto to_world = [&](Vec3 v) { return b.ground ? engine::turned(b.where.turn, v) : v; };
            for (int k = 0; k < t.count; ++k) {
                const TouchPoint& p = t.point[static_cast<std::size_t>(k)];
                const Vec3 on_body = to_world(p.on_a);
                out.push_back({{i, b.round}, to_world(t.away), p.gap, to_world(p.on_b), on_body, b.velocity + cross(b.spin, on_body)});
            }
        }
    }
}

void World::passing(Place middle, float reach, std::vector<Passing>& out) const {
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        if (!b.alive || b.per_kilo <= 0) {
            continue;
        }
        const Vec3 half_way = b.moved * 0.5f, offset = b.where.at - middle - half_way;  // from the middle of its way
        const float all = reach + b.reach + length(half_way);
        if (dot(offset, offset) <= all * all) {
            out.push_back({{i, b.round}, b.solid, b.where, b.moved});
        }
    }
}

void World::around(Place middle, float reach, std::vector<Standing>& out) const {
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        const Vec3 offset = b.where.at - middle;
        if (b.alive && (b.ground || dot(offset, offset) <= (reach + b.reach) * (reach + b.reach))) {  // ground may lie far from its own middle
            out.push_back({{i, b.round}, b.solid, b.where, b.ground.get(), b.reach, b.per_kilo > 0});
        }
    }
}

}  // namespace engine::rigid
