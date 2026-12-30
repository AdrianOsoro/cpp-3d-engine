#include "engine/rigid/pool.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "engine/rigid/outline.hpp"

namespace engine::rigid {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kDragged = 0.5f;  // of the water that a body takes the place of, so much goes along with it. Exact for a ball far below the surface
constexpr float kCalms = 1.5f;    // a second, of the water that goes along: what waves carry off. Drag alone hardly slows what moves slowly, and things would bob for minutes

float length(Vec3 v) { return std::sqrt(dot(v, v)); }

// Each face is cut at the surface, and makes a pyramid with a point that lies in the surface. The lid needs none: its pyramid would be flat.
Under under_box(Vec3 half, Quat turn, float level) {
    const std::array<Vec3, 3> axis{turned(turn, {half.x, 0, 0}), turned(turn, {0, half.y, 0}), turned(turn, {0, 0, half.z})};
    const Vec3 top{0, level, 0};
    float six = 0;  // times the volume
    Vec3 sum;
    for (std::size_t i = 0; i < 3; ++i) {
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 out = axis[i] * side, u = axis[(i + 1) % 3] * side, v = axis[(i + 2) % 3];
            Outline face;
            face.count = 4;
            face.corner[0].at = out - u - v, face.corner[1].at = out + u - v, face.corner[2].at = out + u + v, face.corner[3].at = out - u + v;
            face = cut(face, {0, 1, 0}, level, 4);
            const Vec3 a = face.corner[0].at - top;
            for (int k = 2; k < face.count; ++k) {
                const Vec3 b = face.corner[static_cast<std::size_t>(k - 1)].at - top, c = face.corner[static_cast<std::size_t>(k)].at - top;
                const float now = dot(a, cross(b, c));
                six += now;
                sum = sum + (a + b + c) * (now / 4);
            }
        }
    }
    return six > 0 ? Under{six / 6, top + sum * (1 / six)} : Under{};
}

Under under_ball(float radius, float level) {
    const float deep = std::clamp(level + radius, 0.0f, 2 * radius), over = 2 * radius - deep;
    if (deep == 0) {
        return {};
    }
    return {kPi * deep * deep * (3 * radius - deep) / 3, {0, -3 * over * over / (4 * (3 * radius - deep)), 0}};
}

// Of a round slice of radius 1 the part on one side of a line, `at` from the middle: its area, and how far off its middle lies.
struct Segment {
    float area, off;
};
Segment segment(float at) {
    at = std::clamp(at, -1.0f, 1.0f);
    const float edge = std::sqrt(1 - at * at), area = std::acos(-at) + at * edge;
    return {area, area > 1e-6f ? -2 * edge * edge * edge / (3 * area) : 0};
}

// In slices across its axis. When it stands upright a slice would be wet or dry all at once, so it counts as leaning by its own thickness.
Under under_capsule(Vec3 half, Quat turn, float level) {
    constexpr int kSlices = 24;
    const float radius = half.x, whole = half.y + radius, thick = 2 * whole / kSlices;
    const Vec3 along = turned(turn, {0, 1, 0}), rising = Vec3{0, 1, 0} - along * along.y;
    const float lies = length(rising);  // 1: flat, 0: upright
    const Vec3 up = lies > 1e-4f ? rising * (1 / lies) : Vec3{};
    Under all;
    for (int i = 0; i < kSlices; ++i) {
        const float at = -whole + (static_cast<float>(i) + 0.5f) * thick, beyond = std::max(std::abs(at) - half.y, 0.0f);
        const float wide = std::sqrt(std::max(radius * radius - beyond * beyond, 0.0f)), room = wide * lies + thick / 2 * std::abs(along.y);
        const Segment wet = segment((level - at * along.y) / room);
        const float volume = wet.area * wide * wide * thick;
        all.volume += volume;
        all.middle = all.middle + (along * at + up * (wet.off * wide)) * volume;
    }
    return all.volume > 0 ? Under{all.volume, all.middle * (1 / all.volume)} : Under{};
}

// Seen from above. Of a capsule a little too much.
float flat_area(const Solid& s, Quat turn) {
    if (s.shape == Shape::ball) {
        return kPi * s.half.x * s.half.x;
    }
    const Vec3 h = outside(s), up = turned(back(turn), {0, 1, 0});
    return 4 * (h.y * h.z * std::abs(up.x) + h.x * h.z * std::abs(up.y) + h.x * h.y * std::abs(up.z));
}

struct Shaped {     // how the water sees a solid along its own three axes
    Vec3 against;   // square metres, times how badly that side slips through the water (the "drag coefficient")
    Vec3 round;     // the same against turning, metres^5
};
Shaped shaped(const Solid& s) {
    constexpr float kFlat = 1.05f, kRound = 0.47f, kLog = 0.8f;  // of a cube, a ball, and a cylinder that comes sideways
    if (s.shape == Shape::ball) {
        const float area = kRound * kPi * s.half.x * s.half.x;
        return {{area, area, area}, {}};
    }
    const Vec3 h = outside(s);
    if (s.shape == Shape::capsule) {
        const float side = kLog * 4 * h.x * h.y, tumbles = kLog * h.x * h.y * h.y * h.y * h.y / 2;
        return {{side, kRound * kPi * h.x * h.x, side}, {tumbles, 0, tumbles}};
    }
    const auto turning = [](float wide, float a, float b) { return kFlat * wide * (a * a * a * a + b * b * b * b) / 2; };
    return {Vec3{h.y * h.z, h.x * h.z, h.x * h.y} * (4 * kFlat), {turning(h.x, h.y, h.z), turning(h.y, h.x, h.z), turning(h.z, h.x, h.y)}};
}

}  // namespace

float volume(const Solid& s) {
    switch (s.shape) {
        case Shape::ball: return 4 * kPi / 3 * s.half.x * s.half.x * s.half.x;
        case Shape::capsule: return kPi * s.half.x * s.half.x * (2 * s.half.y + 4 * s.half.x / 3);
        case Shape::box: break;
    }
    return 8 * s.half.x * s.half.y * s.half.z;
}

Under under(const Solid& solid, Quat turn, float level) {
    switch (solid.shape) {
        case Shape::ball: return under_ball(solid.half.x, level);
        case Shape::capsule: return under_capsule(solid.half, turn, level);
        case Shape::box: break;
    }
    return under_box(solid.half, turn, level);
}

float Pool::taken_along(BodyId body, float along) {
    if (before_.size() <= body.slot) {
        before_.resize(body.slot + 1U);
    }
    Before& before = before_[body.slot];
    const float had = before.round == body.round && before.act + 1 == acts_ ? before.along : 0;
    before = {body.round, acts_, along};
    return std::max(along - had, 0.0f);
}

void Pool::act_on(World& world, const Standing& body, float seconds) {
    const float level = static_cast<float>(setup_.high.y - body.where.at.y);
    if (level <= -body.reach) {
        return;
    }
    const Under part = under(body.solid, body.where.turn, level);
    const Place at = body.where.at + part.middle;
    if (part.volume <= 0 || at.x < setup_.low.x || at.x > setup_.high.x || at.z < setup_.low.z || at.z > setup_.high.z || at.y < setup_.low.y) {
        return;
    }
    if (changed_) {
        world.wake(body.body);
    }
    if (world.asleep(body.body)) {
        return;
    }
    const float share = std::min(part.volume / volume(body.solid), 1.0f), water = setup_.density * part.volume;
    // The lift changes while the body rises and falls: by `stiff` newtons for each metre, as long as the surface cuts it. What floats high, such as a
    // sheet of foam, falls farther in one step than it lies deep, and would never come to rest. So the lift is taken where the body will be at
    // the end of the step ("implicit"). Written out, that is a film of water that goes along, and a push against the speed; both vanish for short steps.
    const float stiff = level < body.reach ? setup_.density * setup_.gravity * flat_area(body.solid, body.where.turn) : 0, film = stiff * seconds * seconds;
    const float along = kDragged * water + film;
    const float mass = world.mass(body.body), whole = mass + along;
    const Vec3 lift{0, water * setup_.gravity - stiff * seconds * world.velocity(body.body).y, 0};
    const Vec3 spin = world.spin(body.body), past = world.velocity(body.body) + cross(spin, part.middle) - setup_.flow;
    // Against each side by itself. In one step it takes at most half the speed, so that however light the body is, drag never turns it round.
    const Shaped sides = shaped(body.solid);
    const Quat home = back(body.where.turn);
    const float half_density = setup_.density * setup_.drag * share / 2;
    const auto slowed = [&](float speed, float by, float heavy) {
        const float rate = by * half_density * std::abs(speed) / heavy + kCalms * setup_.drag * along / whole;
        return std::min(rate, 0.5f / seconds);
    };
    const Vec3 v = turned(home, past);
    const Vec3 drag = turned(body.where.turn, Vec3{slowed(v.x, sides.against.x, whole) * v.x, slowed(v.y, sides.against.y, whole) * v.y, slowed(v.z, sides.against.z, whole) * v.z}) * -whole;
    const Vec3 w = turned(home, spin), l = turned(home, world.angular_momentum(body.body));
    const float settles = stiff * seconds / whole;  // the same for its leaning
    const auto held = [&](float spin_now, float momentum, float by) {
        const float heavy = std::abs(spin_now) > 1e-6f ? momentum / spin_now : 1;
        return (slowed(spin_now, by, heavy) + settles) * momentum;
    };
    const float new_water = taken_along(body.body, along);
    const Vec3 slap = past * (-new_water / seconds);
    const float more = whole / mass;  // the water dragged along makes it slower to turn as well
    const Vec3 brake = turned(body.where.turn, Vec3{held(w.x, l.x * more, sides.round.x), held(w.y, l.y * more, sides.round.y), held(w.z, l.z * more, sides.round.z)}) * -1 - world.angular_momentum(body.body) * (new_water / (mass * seconds));
    world.carry(body.body, lift + drag + slap, cross(part.middle, lift + drag + slap) + brake, along);
    wet_.push_back({body.body, share, past});
}

void Pool::act(World& world, float seconds) {
    ++acts_;
    wet_.clear();
    near_.clear();
    const Vec3 half = (setup_.high - setup_.low) * 0.5f;
    world.around(setup_.low + half, length(half), near_);
    for (const Standing& body : near_) {
        if (body.moves) {
            act_on(world, body, seconds);
        }
    }
    changed_ = false;
}

}  // namespace engine::rigid
