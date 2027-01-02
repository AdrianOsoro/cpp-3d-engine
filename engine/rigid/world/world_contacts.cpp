// The first half of a step: which bodies are near each other, where they touch, and with which push each point begins.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>
#include <tuple>
#include <utility>

#include "engine/rigid/shapes/on_way.hpp"
#include "engine/rigid/shapes/outline.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

// For bodies that are a metre thick, see Rules::finest.
constexpr float kLook = 0.02f;         // a gap up to which points are kept ready
constexpr float kSamePlace = 0.02f;    // metres: a point so near to where one was a step ago is that one
constexpr float kSamePush = 0.95f;     // cosine: of several directions, the one that this was a step ago

}  // namespace

// Each point begins with the push that it had a step ago, so that what rests stays at rest. It is known again by its name, or, if it has a new
// one, by its place: two boxes that lie on each other can be looked at from either side, and all names change when the other side wins.
void World::remember(Contact& c, const Contact& was) {
    c.part = was.part;
    std::array<bool, 4> found{}, given{};
    const auto take = [&](std::size_t i, std::size_t m) {
        const Contact::Point& q = was.point[m];
        c.point[i].push = q.push, c.point[i].per_push = q.per_push;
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
        float far = c.fine.of(kSamePlace);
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

World::Bound World::just_round(std::uint32_t slot) const {
    const Body& b = bodies_[slot];
    Vec3 wide{b.reach, b.reach, b.reach}, middle;
    if (b.ground || b.solid.shape == Shape::box || b.solid.shape == Shape::hull) {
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
    const Place at = b.ground ? b.where.at + middle : b.where.at;
    const auto low = [](double from, float by) { return from - static_cast<double>(by); };
    return {low(at.x, wide.x), low(at.x, -wide.x), low(at.y, wide.y), low(at.y, -wide.y), low(at.z, wide.z), low(at.z, -wide.z), slot, b.lead, active(slot)};
}

// What the forces of carry() will do to the body in this step is known before. A light one that is pushed hard would be at the other side of a wall
// before it had any speed to be seen by.
// Of what sleeps it says nothing: that stays where it is, whatever presses on it.
bool World::carries(const Body& b) { return !b.asleep && (b.force != Vec3{} || b.turning != Vec3{} || b.along != 0); }
Vec3 World::pulled(const Body& limb) const {
    const Body& b = bodies_[limb.lead];
    return carries(b) ? (b.force - rules_.gravity * b.along) * (b.per_kilo / (1 + b.along * b.per_kilo)) : Vec3{};
}
float World::whirled(const Body& limb) const {
    const Body& b = bodies_[limb.lead];
    return carries(b) ? length(b.loose * b.turning) * (length(limb.lies.at) + limb.reach) : 0;
}
float World::hurries(const Body& b, float seconds) const { return carries(bodies_[b.lead]) ? (length(pulled(b)) + whirled(b)) * seconds : 0; }

// Also what it will reach within this step: a fast body must not be on the other side of a wall before anybody looks.
World::Bound World::bound_of(std::uint32_t slot, float seconds) const {
    Bound all = just_round(slot);
    if (const Body& b = bodies_[slot]; all.active) {
        const double ahead = std::max({kLook * size_of(b), kRoundedOff * b.reach, unsure_}) + (length(b.velocity) + length(rules_.gravity) * seconds + length(b.spin) * b.reach + hurries(b, seconds)) * seconds;
        all.x0 -= ahead, all.y0 -= ahead, all.z0 -= ahead, all.x1 += ahead, all.y1 += ahead, all.z1 += ahead;
    }
    return all;
}

// Those who are awake among each other, sorted along x; and what stands or sleeps near each of them, from the tree. So what stands about costs nothing.
void World::find_pairs(float seconds) {
    bounds_.clear();
    for (const BoxRow::Entry& one : awake_places_.all()) {  // they are nearly in order already
        bounds_.push_back(bound_of(one.what, seconds));
    }
    const std::size_t known = bounds_.size();
    for (const std::uint32_t i : awake_) {
        each_solid(i, [&](std::uint32_t slot) {
            if (still_.has(slot)) {  // new, or it has just woken up
                bounds_.push_back(bound_of(slot, seconds));
            }
        });
    }
    const auto before = [](const Bound& a, const Bound& b) { return a.x0 < b.x0; };
    if (bounds_.size() > known) {
        std::ranges::sort(bounds_, before);
    } else {
        sort_nearly_sorted(bounds_, before);
    }
    pairs_.clear();
    const auto pair_up = [&](const Bound& a, const Bound& b) {
        if (a.lead != b.lead && a.y0 <= b.y1 && b.y0 <= a.y1 && a.z0 <= b.z1 && b.z0 <= a.z1) {
            pairs_.push_back(static_cast<std::uint64_t>(std::min(a.body, b.body)) << 32 | std::max(a.body, b.body));
        }
    };
    for (std::size_t i = 0; i < bounds_.size(); ++i) {
        const Bound& a = bounds_[i];
        for (std::size_t j = i + 1; j < bounds_.size() && bounds_[j].x0 <= a.x1; ++j) {
            pair_up(a, bounds_[j]);
        }
        still_.touching(box_round({a.x0, a.y0, a.z0}, {a.x1, a.y1, a.z1}), [&](std::uint32_t slot) {
            if (active(slot)) {
                return;  // it is in the row above
            }
            if (const Bound b = bound_of(slot, seconds); a.x0 <= b.x1 && b.x0 <= a.x1) {
                pair_up(a, b);
            }
        });
    }
    if (!apart_.empty()) {
        std::erase_if(pairs_, [&](std::uint64_t pair) {
            const std::uint32_t one = bodies_[pair >> 32].lead, two = bodies_[static_cast<std::uint32_t>(pair)].lead;
            return std::ranges::binary_search(apart_, static_cast<std::uint64_t>(std::min(one, two)) << 32 | std::max(one, two));
        });
    }
    std::ranges::sort(pairs_);  // in one order, whatever the sorting along x did: the solver's result depends on it
}

// By the smaller one of those that can move: a coin that lies on the floor of a house is still a coin.
Fine World::fine_of(const Body& a, const Body& b) const {
    const auto size = [&](const Body& body) { return bodies_[body.lead].per_kilo > 0 ? size_of(body) : std::numeric_limits<float>::infinity(); };
    const float least = std::min(size(a), size(b));
    const float far = std::min(std::max(a.reach, b.reach), length(b.where.at - a.where.at) + std::min(a.reach, b.reach));  // the farthest place where they can touch
    return {std::isinf(least) ? 1 : least, std::max(kRoundedOff * far, unsure_)};
}

// The gap up to which two bodies could close in within this step.
float World::look_ahead(const Body& a, const Body& b, float seconds) const {
    const float nearing = length(b.velocity - a.velocity) + length(rules_.gravity) * seconds + length(a.spin) * a.reach + length(b.spin) * b.reach + hurries(a, seconds) + hurries(b, seconds);
    return fine_of(a, b).of(kLook) + nearing * seconds;
}

// A contact pushes as if both were endless flat walls there. That is right for two that will meet, but one that is fast is stopped by the nearest
// edge of what it would only have passed. So where they are still far apart it is looked at whether they meet at all. How they turn and fall
// within the step is not known yet, and so by that much they may miss each other and count as meeting. What carry() does to their speed is known: a
// push from a standstill goes only a little more than half as far as one at the end speed, and its way bends off the straight one by an eighth of that.
bool World::flies_past(const Body& a, const Body& b, const Touch& t, float seconds, float& places) const {
    const Vec3 pull = (pulled(b) - pulled(a)) * (seconds * seconds);
    const float finer = 1 / static_cast<float>(2 * rules_.parts);  // the speed changes at the beginning of each part, so it goes that much farther
    const Vec3 way = (b.velocity - a.velocity) * seconds + pull * (0.5f + finer);
    const float thin = std::min(thinnest(a.solid), thinnest(b.solid));
    if (dot(way, way) <= thin * thin || std::ranges::any_of(t.point.begin(), t.point.begin() + t.count, [&](const TouchPoint& p) { return p.gap < thin; })) {
        return false;
    }
    const float unsure = fine_of(a, b).of(kLook) + (length(rules_.gravity) * seconds + length(a.spin) * a.reach + length(b.spin) * b.reach + (whirled(a) + whirled(b)) * seconds) * seconds + length(pull) * (0.125f + finer / 2);
    constexpr float kMostExact = 1e6f;
    Places looked{.most = rules_.exact ? kMostExact : Places{}.most};
    const bool meets = touches_on_way(a.solid, a.where, b.solid, {b.where.at + way, b.where.turn}, way, unsure, &looked);
    places = looked.wanted > looked.most ? looked.wanted : 0;
    return !meets;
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
        land.ground->touch(body.solid, in * body.where.turn, engine::turned(in, body.where.at - land.where.at), look_ahead(a, b, seconds), found, fine_of(a, b));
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
    std::swap(known_, known_before_);
    known_.clear();
    auto known_then = known_before_.cbegin();
    const auto flat = [](const Body& b) { return !b.ground && (b.solid.shape == Shape::hull || b.solid.shape == Shape::box); };
    const auto key = [](const Contact& c) { return static_cast<std::uint64_t>(c.limb_a) << 32 | c.limb_b; };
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
        c.full = t.full;
        const Vec3 more_a = from_lead({c.limb_a, 0}), more_b = from_lead({c.limb_b, 0});
        // touch() gives the point halfway between the two. While they are still far apart that is far from both, and a push there is one on a long lever:
        // of fast spin that makes ever more, from nothing, a ball of 5 cm by another one 2 m away. So those are pushed where their own surface is.
        // And of something small even if it does not spin: the first push turns it, on a lever longer than itself, and the next one finds the point elsewhere.
        // Not what hangs on a joint: in three of sixty piles of people that tore somebody apart, and why is not known.
        const bool whirls = std::max(length(bodies_[c.a].spin), length(bodies_[c.b].spin)) * seconds > std::numbers::pi_v<float> / 4 * static_cast<float>(rules_.parts);
        const bool joined = bodies_[c.a].family != UINT32_MAX || bodies_[c.b].family != UINT32_MAX;
        const auto wide = [&](std::uint32_t lead, std::uint32_t limb) { return bodies_[lead].per_kilo > 0 ? bodies_[limb].reach : std::numeric_limits<float>::infinity(); };
        const float smaller = std::min(wide(c.a, c.limb_a), wide(c.b, c.limb_b));
        for (int i = 0; i < t.count; ++i) {
            const TouchPoint& from = t.point[static_cast<std::size_t>(i)];
            Contact::Point& p = c.point[static_cast<std::size_t>(i)];
            const Vec3 half = (whirls || (!joined && from.gap > smaller)) && from.gap > c.fine.of(kLook) ? t.away * (from.gap / 2) : Vec3{};
            p.on_a = from.on_a + more_a - half, p.on_b = from.on_b + more_b + half, p.gap = from.gap, p.name = from.name;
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
        if (const Body &a = bodies_[pair >> 32], &b = bodies_[static_cast<std::uint32_t>(pair)]; !rules_.exact && (a.hull || b.hull) && flat(a) && flat(b)) {
            for (; known_then != known_before_.cend() && known_then->pair < pair; ++known_then) {
            }
            last.known = static_cast<std::uint32_t>(known_.size());
            known_.push_back(known_then != known_before_.cend() && known_then->pair == pair ? *known_then : KnownPair{.pair = pair, .known = {}});
        }
        const auto add_one = [&]() -> Contact& {
            Contact& c = contacts_.emplace_back();
            c.limb_a = static_cast<std::uint32_t>(pair >> 32), c.limb_b = static_cast<std::uint32_t>(pair);
            c.a = bodies_[c.limb_a].lead, c.b = bodies_[c.limb_b].lead;
            c.fine = fine_of(bodies_[c.limb_a], bodies_[c.limb_b]);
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
        const Body &a = bodies_[c.limb_a], &b = bodies_[c.limb_b];
        if (last.sleeps) {
            return;
        }
        if (!a.ground && !b.ground) {
            const Touch t = touch(a.solid, a.where.turn, b.solid, b.where.turn, b.where.at - a.where.at, look_ahead(a, b, seconds), c.fine, last.known < known_.size() ? &known_[last.known].known : nullptr);
            write_down(c, t);
            if (t.count > 0 && flies_past(a, b, t, seconds, c.places)) {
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
    for (const Contact& c : contacts_) {
        if (c.places > 0) {
            told_.push_back({Limit::way, static_cast<double>(c.places), body_of(c.limb_b)});
        }
        if (c.full) {
            told_.push_back({Limit::outline, static_cast<double>(std::tuple_size_v<decltype(Outline::corner)>), body_of(c.limb_b)});
        }
    }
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

}  // namespace engine::rigid
