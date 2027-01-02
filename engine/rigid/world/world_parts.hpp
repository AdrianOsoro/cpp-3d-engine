// What the files of World share: world.cpp, which moves the bodies, world_contacts.cpp, which finds where they touch, and world_joints.cpp, which
// holds together what is joined.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "engine/base/jobs.hpp"
#include "engine/base/maths.hpp"
#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

constexpr float kRoundedOff = 16 * 0x1p-23f;  // of how far off something is: a float is not to be trusted with less

// What the setup says that it weighs, and where that lies as seen from its solid. Throws as checked() does.
Solid solid_in(const Setup& s);  // throws std::invalid_argument for a hull that nobody keeps
Heavy weight_in(const Setup& s);

inline Soft soft(float hertz, float damping, float part) {
    const float omega = 2 * std::numbers::pi_v<float> * hertz, a1 = 2 * damping + part * omega, a2 = part * omega * a1, a3 = 1 / (1 + a2);
    return {omega / a1, a2 * a3, a3};
}

// Built into its callers by force: as a call of its own it made the whole step a third slower.
// What never moves is not written at all: bodies of several islands lie on the same ground, and several threads read it.
[[gnu::always_inline]] inline void World::change(Body& b, Vec3 push, Vec3 turning) {
    if (b.per_kilo > 0) {
        b.velocity = b.velocity + push * b.per_kilo;
        b.spin = b.spin + b.loose * turning;
    }
}

// The speeds of a body while several pushes come one after another. keep() gives them back to it; what never moves is not written, as in change().
struct World::Faster {
    Body& body;
    Vec3 velocity = body.velocity, spin = body.spin;
    explicit Faster(Body& of) : body(of) {}
    [[gnu::always_inline]] void change(Vec3 push, Vec3 turning) {
        if (body.per_kilo > 0) {
            velocity = velocity + push * body.per_kilo;
            spin = spin + body.loose * turning;
        }
    }
    void keep() const {
        if (body.per_kilo > 0) {
            body.velocity = velocity, body.spin = spin;
        }
    }
};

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

}  // namespace engine::rigid
