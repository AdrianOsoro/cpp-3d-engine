#include "engine/rigid/soft/soft_body.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "engine/rigid/shapes/ground.hpp"
#include "engine/rigid/soft/must.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr float kSlack = 0.01f;       // metres farther than it moves a point looks for what it may touch
constexpr float kComesOut = 1;        // metres a second: so fast a point that lies in something is pushed out
constexpr float kKnocks = 0.3f;       // metres a second: what a point hits so fast wakes
constexpr float kTrembles = 0.005f, kStillFor = 0.5f;  // metres, seconds: a point that stays within that for so long is still, however fast it trembles
constexpr float kFarthest = 1;        // metres from the origin: then that moves along. A part moves a point by a hundredth of a millimetre, and the speed comes
                                      // out of that: farther out the numbers are too coarse for it
constexpr unsigned kBrakesEvery = 3;  // parts. Odd, or it would always come after the same direction, and what trembles there and back would add up

}  // namespace

SoftBody::SoftBody(SoftPlan plan, const Transform& where) : plan_(std::move(plan)), origin_(where.at) {
    const std::size_t count = plan_.points.size();
    must(count > 0 && plan_.weighs.size() == count && plan_.parts > 0 && plan_.thick > 0, "a soft body needs points, a weight for each, a thickness and parts");
    must(std::ranges::all_of(plan_.weighs, [](float w) { return w > 0 && std::isfinite(w); }), "each point of a soft body has to weigh something");
    must(plan_.skin.size() % 3 == 0 && std::ranges::all_of(plan_.skin, [&](std::uint32_t p) { return p < count; }), "the skin of a soft body has a wrong point");
    must(plan_.stiff > 0 && plan_.squeezes >= 0 && plan_.squeezes < 0.5f, "a soft body needs some stiffness, and to be squeezed by less than a half");
    for (std::size_t i = 0; i < count; ++i) {
        at_.push_back(turned(where.turn, plan_.points[i]));
        per_kilo_.push_back(1 / plan_.weighs[i]);
    }
    was_ = began_ = rests_ = at_;
    speed_.resize(count);
    // From Young's modulus and Poisson's ratio. The first number of the usual pair counts the second once more, because what keeps the shape also wants
    // to shrink it, and the volume has to hold against that (Smith et al., "Stable Neo-Hookean Flesh Simulation", 2018).
    shear_ = plan_.stiff / (2 * (1 + plan_.squeezes));
    bulk_ = plan_.stiff * plan_.squeezes / ((1 + plan_.squeezes) * (1 - 2 * plan_.squeezes)) + shear_;
    lay_ties();
    lay_pieces();
}

void SoftBody::hold(std::uint32_t point) {
    let_go(point);
    per_kilo_[point] = 0, speed_[point] = {};
}
void SoftBody::hold(std::uint32_t point, const World& world, BodyId body) {
    let_go(point);
    const Transform& where = world.where(body);
    holders_.push_back({.point = point, .body = body, .on_body = turned(back(where.turn), at(point) - where.at)});
}
void SoftBody::put(std::uint32_t point, Place at) {
    if (per_kilo_[point] == 0) {
        at_[point] = at - origin_;
        disturbed_ = true;
        wake();
    }
}
void SoftBody::let_go(std::uint32_t point) {
    std::erase_if(holders_, [&](const Holder& h) { return h.point == point; });
    per_kilo_[point] = 1 / plan_.weighs[point];
    disturbed_ = true;
    wake();
}
void SoftBody::push(std::uint32_t point, Vec3 push) {
    speed_[point] = speed_[point] + push * per_kilo_[point];
    wake();
}
void SoftBody::push_all(Vec3 speed) {
    for (std::size_t i = 0; i < speed_.size(); ++i) {
        speed_[i] = per_kilo_[i] > 0 ? speed_[i] + speed : Vec3{};
    }
    wake();
}

float SoftBody::volume() const {
    float all = 0;
    for (const std::array<std::uint32_t, 4>& corner : plan_.pieces) {
        const Vec3 a = at_[corner[0]];
        all += determinant(Mat3{{at_[corner[1]] - a, at_[corner[2]] - a, at_[corner[3]] - a}}) / 6;
    }
    return all;
}

void SoftBody::act(World& world, float seconds, Vec3 wind) {
    move(world, seconds, wind);
    push_back(world, seconds);
}

void act(World& world, std::span<SoftBody> bodies, float seconds, Vec3 wind, Jobs* jobs) {
    share_out(jobs, bodies.size(), 1, [&](std::size_t i) { bodies[i].move(world, seconds, wind); });
    for (SoftBody& body : bodies) {
        body.push_back(world, seconds);
    }
}

void SoftBody::move(const World& world, float seconds, Vec3 wind) {
    moved_ = false;
    if (length(at_[0]) > kFarthest) {
        const Vec3 shift = at_[0];
        origin_ = origin_ + shift;
        for (Vec3& at : at_) {
            at = at - shift;
        }
        for (Vec3& at : rests_) {
            at = at - shift;
        }
    }
    near_.clear(), contacts_.clear();
    std::erase_if(holders_, [&](const Holder& h) { return !world.alive(h.body); });
    find_contacts(world, seconds);
    for (const Holder& h : holders_) {
        near_of(world, h.body);
    }
    if (asleep_) {
        const bool stirred = std::ranges::any_of(near_, [&](const Near& n) { return n.moves && !world.asleep(n.body); }) || dot(wind, wind) > 0;
        if (!stirred) {
            return;
        }
        wake();
    }
    passed_ = 0, moved_ = true;
    const float part_of = seconds / static_cast<float>(plan_.parts);
    for (int k = 0; k < plan_.parts; ++k) {
        part(world, wind, part_of, parts_ % 2 == 0);
        if (++parts_ % kBrakesEvery == 0 && plan_.brakes > 0) {
            hold_together(part_of * kBrakesEvery, parts_ % 2 == 0, true);
        }
    }
    fall_asleep(world, seconds);
}

std::uint32_t SoftBody::near_of(const World& world, BodyId body) {
    const auto found = std::ranges::find(near_, body, &Near::body);
    if (found == near_.end()) {
        near_.push_back({.body = body, .middle = world.where(body).at - origin_, .velocity = world.velocity(body), .spin = world.spin(body), .moved = {}, .turned = {}, .push = {}, .turning = {}, .moves = world.mass(body) > 0, .sleeps = world.asleep(body)});
        return static_cast<std::uint32_t>(near_.size() - 1);
    }
    return static_cast<std::uint32_t>(found - near_.begin());
}

// Once for the whole step: each point gets a plane that it must not pass, and which goes along with the body.
void SoftBody::find_contacts(const World& world, float seconds) {
    began_ = at_;
    Vec3 low = at_[0], high = low;
    float fastest = 0;
    for (std::size_t i = 0; i < at_.size(); ++i) {
        const Vec3 p = at_[i];
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)}, high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        fastest = std::max(fastest, length(speed_[i]));
    }
    const Vec3 middle = (low + high) * 0.5f;
    const float wide = length(high - low) / 2, falls = length(world.rules().gravity) * seconds;
    standing_.clear();
    constexpr float kFastest = 100;  // metres a second: who comes from farther away is not looked for
    world.around(origin_ + middle, wide + plan_.thick + kSlack + kFastest * seconds, standing_);
    const Solid point{.shape = Shape::ball, .half = {plan_.thick, plan_.thick, plan_.thick}};
    std::vector<Touch> touches;
    for (const Standing& s : standing_) {
        const Vec3 speed = world.velocity(s.body), spin = world.spin(s.body), to_middle = s.where.at - origin_;
        const float body_moves = (length(speed) + length(spin) * s.reach) * seconds;
        if (s.ground == nullptr && length(to_middle - middle) > s.reach + wide + plan_.thick + kSlack + body_moves + (fastest + falls) * seconds) {
            continue;
        }
        if (s.solid.shape == Shape::box && s.ground == nullptr) {
            touch_corners(world, s, to_middle, body_moves + (fastest + falls) * seconds + kSlack);
        }
        const Quat in = back(s.where.turn);
        for (std::uint32_t i = 0; i < at_.size(); ++i) {
            const Vec3 offset = at_[i] - to_middle;
            const float reach = (length(speed_[i]) + falls) * seconds + body_moves + kSlack;
            if (per_kilo_[i] == 0 || (s.ground == nullptr && length(offset) > s.reach + plan_.thick + reach) || std::ranges::any_of(holders_, [&](const Holder& h) { return h.point == i && h.body == s.body; })) {
                continue;
            }
            touches.clear();
            if (s.ground != nullptr) {
                s.ground->touch(point, in, turned(in, offset), reach, touches);
                for (Touch& t : touches) {
                    t.away = turned(s.where.turn, t.away), t.point[0].on_a = turned(s.where.turn, t.point[0].on_a);
                }
            } else {
                touches.push_back(touch(s.solid, s.where.turn, point, {}, offset, reach));
            }
            for (const Touch& t : touches) {
                if (t.count > 0) {
                    contacts_.push_back({{i, i, i}, {1, 0, 0}, near_of(world, s.body), t.away, t.point[0].on_a, world.asleep(s.body) ? 0 : world.gives(s.body, t.point[0].on_a, t.away), std::sqrt(plan_.friction * world.friction(s.body)), t.point[0].gap});
                }
            }
        }
    }
}

// Where a corner of a box meets a triangle of the skin. The corner belongs on the side where the box has its middle, so cloth holds from both sides.
void SoftBody::touch_corners(const World& world, const Standing& body, Vec3 middle, float reach) {
    std::array<Vec3, 8> corners;
    Vec3 low = middle, high = middle;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const Vec3 half = body.solid.half;
        corners[i] = turned(body.where.turn, {(i & 1) != 0 ? half.x : -half.x, (i & 2) != 0 ? half.y : -half.y, (i & 4) != 0 ? half.z : -half.z});
        const Vec3 p = middle + corners[i];
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)}, high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    const float wide = reach + plan_.thick, deepest = std::min({body.solid.half.x, body.solid.half.y, body.solid.half.z});
    for (std::size_t i = 0; i < plan_.skin.size(); i += 3) {
        const std::array<std::uint32_t, 3> p{plan_.skin[i], plan_.skin[i + 1], plan_.skin[i + 2]};
        const Vec3 a = at_[p[0]], b = at_[p[1]], c = at_[p[2]];
        if (std::max({a.x, b.x, c.x}) < low.x - wide || std::min({a.x, b.x, c.x}) > high.x + wide || std::max({a.y, b.y, c.y}) < low.y - wide || std::min({a.y, b.y, c.y}) > high.y + wide ||
            std::max({a.z, b.z, c.z}) < low.z - wide || std::min({a.z, b.z, c.z}) > high.z + wide) {
            continue;
        }
        const Vec3 one = b - a, two = c - a, across = cross(one, two);
        const float twice = length(across);
        if (twice <= 0) {
            continue;
        }
        const Vec3 face = across * (1 / twice), out = face * (dot(middle - a, face) > 0 ? -1.0f : 1.0f);  // away from the box
        for (const Vec3 corner : corners) {
            const Vec3 from = middle + corner - a;
            const float gap = -dot(from, out) - plan_.thick;
            const float third = dot(cross(one, from), face) / twice, second = dot(cross(from, two), face) / twice, first = 1 - second - third;
            if (gap < reach && gap > -deepest && first >= 0 && second >= 0 && third >= 0) {
                contacts_.push_back({p, {first, second, third}, near_of(world, body.body), out, corner, world.asleep(body.body) ? 0 : world.gives(body.body, corner, out), std::sqrt(plan_.friction * world.friction(body.body)), gap});
            }
        }
    }
}

void SoftBody::part(const World& world, Vec3 wind, float seconds, bool forwards) {
    passed_ += seconds;
    blow(wind, seconds);
    const Vec3 falls = world.rules().gravity * seconds;
    for (std::size_t i = 0; i < at_.size(); ++i) {
        was_[i] = at_[i];
        if (per_kilo_[i] > 0) {
            at_[i] = at_[i] + (speed_[i] + falls) * seconds;
        }
    }
    for (Near& n : near_) {
        if (n.moves && !n.sleeps) {
            n.velocity = n.velocity + falls;  // as the world will have it: else what lies here would weigh nothing until then, and tremble
        }
        n.moved = n.moved + n.velocity * seconds, n.turned = n.turned + n.spin * seconds;
    }
    hold_together(seconds, forwards, false);
    for (const Holder& h : holders_) {
        solve(world, h, seconds);
    }
    for (const Contact& c : contacts_) {
        solve(world, c, seconds);
    }
    for (std::size_t i = 0; i < at_.size(); ++i) {
        speed_[i] = (at_[i] - was_[i]) * (1 / seconds);
    }
}

// It moves at once: if only its speed changed, the next part would put the same error right once more, and that builds up.
void SoftBody::push_near(const World& world, Near& near, Vec3 arm, Vec3 push, float seconds) {
    if (near.moves) {
        const Vec3 turning = cross(arm, push);
        near.push = near.push + push, near.turning = near.turning + turning;
        if (near.sleeps) {
            return;  // it lies like a rock until something wakes it
        }
        const Vec3 faster = push * (1 / world.mass(near.body)), spins = world.spun_by(near.body, turning);
        near.velocity = near.velocity + faster, near.spin = near.spin + spins;
        near.moved = near.moved + faster * seconds, near.turned = near.turned + spins * seconds;
    }
}

Vec3 SoftBody::middle_of(const Contact& c, const std::vector<Vec3>& of) const { return of[c.points[0]] * c.shares[0] + of[c.points[1]] * c.shares[1] + of[c.points[2]] * c.shares[2]; }

void SoftBody::solve(const World& world, const Contact& c, float seconds) {
    Near& near = near_[c.near];
    const float deep = std::min(c.gap + kComesOut * passed_, 0.0f);  // so deep it may still be in it
    const float gap = c.gap + dot(middle_of(c, at_) - middle_of(c, began_) - near.moved - cross(near.turned, c.on_body), c.out) - deep;
    if (gap >= 0) {
        return;
    }
    float light = 0;
    for (std::size_t k = 0; k < 3; ++k) {
        light += c.shares[k] * c.shares[k] * per_kilo_[c.points[k]];
    }
    const auto shift = [&](Vec3 by) {
        for (std::size_t k = 0; k < 3; ++k) {
            at_[c.points[k]] = at_[c.points[k]] + by * (c.shares[k] * per_kilo_[c.points[k]]);
        }
    };
    if (light + c.gives <= 0) {
        return;  // both are held
    }
    const float up = -gap / (light + c.gives);
    shift(c.out * up);
    const Vec3 slides = middle_of(c, at_) - middle_of(c, was_) - (near.velocity + cross(near.spin, c.on_body)) * seconds, aside = slides - c.out * dot(slides, c.out);
    const float far = length(aside), holds = far > 0 ? std::min(1 / (light + c.gives), c.grip * up / far) : 0;
    shift(aside * -holds);
    push_near(world, near, c.on_body, (aside * holds - c.out * up) * (1 / seconds), seconds);
}

void SoftBody::solve(const World& world, const Holder& h, float seconds) {
    Near& near = near_[near_of(world, h.body)];
    const Vec3 arm = turned(world.where(h.body).turn, h.on_body), off = at_[h.point] - (near.middle + near.moved + arm + cross(near.turned, arm));
    const float far = length(off);
    if (far > 1e-9f) {
        const Vec3 way = off * (1 / far);
        const float light = per_kilo_[h.point], gives = near.sleeps ? 0 : world.gives(h.body, arm, way), pull = light + gives > 0 ? far / (light + gives) : 0;
        at_[h.point] = at_[h.point] - way * (pull * light);
        push_near(world, near, arm, way * (pull / seconds), seconds);
    }
}

void SoftBody::push_back(World& world, float seconds) {
    if (!moved_) {
        world.carry_awake(held_up_);
        return;
    }
    for (const Near& near : near_) {
        if (disturbed_ && near.moves) {
            world.wake(near.body);
        }
    }
    disturbed_ = false;
    for (const Contact& c : contacts_) {
        const Near& near = near_[c.near];
        if (near.moves && world.asleep(near.body) && length(middle_of(c, at_) - middle_of(c, began_)) > kKnocks * seconds && dot(near.push, near.push) > 0) {
            world.wake(near.body);
        }
    }
    held_up_.clear();
    for (const Near& near : near_) {
        if (near.moves && (dot(near.push, near.push) > 0 || dot(near.turning, near.turning) > 0)) {
            held_up_.push_back({near.body, near.push * (1 / seconds), near.turning * (1 / seconds)});
        }
    }
    world.carry_awake(held_up_);
}

// Never before what lies on it: whoever sleeps holds nobody up.
void SoftBody::fall_asleep(const World& world, float seconds) {
    bool still = std::ranges::all_of(near_, [&](const Near& n) { return !n.moves || world.asleep(n.body); });
    for (std::size_t i = 0; i < at_.size() && still; ++i) {
        const Vec3 way = at_[i] - rests_[i];
        still = dot(way, way) < kTrembles * kTrembles;
    }
    if (!still) {
        rests_ = at_;
    }
    still_ = still ? still_ + seconds : 0;
    if (still_ >= kStillFor) {
        asleep_ = true;
        std::ranges::fill(speed_, Vec3{});
    }
}

}  // namespace engine::rigid
