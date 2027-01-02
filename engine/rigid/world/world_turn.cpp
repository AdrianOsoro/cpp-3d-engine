// How a body moves on and turns within a part of a step.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr int kMostGoes = 16;          // in which a fast body turns in one part of a step: with four parts, 3016 radians a second
constexpr int kMostGoesExact = 1'000'000;
constexpr int kMostGoesJoined = 2;     // the same with joints, 754 radians a second with eight parts: they are solved once in a part, and what turns farther meanwhile drives them

}  // namespace

void World::set_loose(Body& b) {
    if (b.per_kilo > 0) {
        const Mat3 r = matrix(b.where.turn);
        b.loose = r * scaling({1 / b.heavy.x, 1 / b.heavy.y, 1 / b.heavy.z}) * flipped(r);
    } else {
        b.loose = scaling({0, 0, 0});
    }
}

Vec3 World::angular_momentum(BodyId id) const {
    const Body& b = lead(id);
    const Vec3 own = engine::turned(back(b.where.turn), b.spin);
    return engine::turned(b.where.turn, {own.x * b.heavy.x, own.y * b.heavy.y, own.z * b.heavy.z});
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
    const int most_goes = b.family != UINT32_MAX ? kMostGoesJoined : rules_.exact ? kMostGoesExact : kMostGoes;
    const float limit = most * static_cast<float>(most_goes);
    if (const float fast = length(b.spin); fast > limit) {
        b.spin = b.spin * (limit / fast);
        b.whirls = std::max(b.whirls, fast);
    }
    // The middle of the way is guessed with the spin at its beginning, and where it turns far also with the one that this gives. Without that a plank with
    // 100 radians a second took energy from nowhere until it whirled about its thinnest axis with 680.
    const int guesses = length(b.spin) * part > std::numbers::pi_v<float> / 16 ? 2 : 1;
    const int goes = static_cast<int>(std::min(std::max(1.0f, std::ceil(length(b.spin) / most)), static_cast<float>(most_goes)));
    const Quat was = b.where.turn;
    for (int i = 0; i < goes; ++i) {
        const float some = part / static_cast<float>(goes);
        const Quat from = b.where.turn;
        if (b.solid.shape == Shape::ball && b.heavy.x == b.heavy.y && b.heavy.y == b.heavy.z) {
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

void World::look_back(Batch& batch) const {
    for (std::uint32_t k = batch.body; k < batch.body_end; ++k) {
        const Body& b = bodies_[moving_[k]];
        if (b.whirls > 0) {
            batch.hit.push_back({Limit::spin, static_cast<double>(b.whirls), body_of(moving_[k])});
        }
        // Whatever of it is no number makes this one none either.
        const double all = b.where.at.x + b.where.at.y + b.where.at.z + static_cast<double>(b.velocity.x + b.velocity.y + b.velocity.z + b.spin.x + b.spin.y + b.spin.z + b.where.turn.w);
        if (!std::isfinite(all)) {
            batch.hit.push_back({Limit::not_finite, 1, body_of(moving_[k])});
        }
    }
}

}  // namespace engine::rigid
