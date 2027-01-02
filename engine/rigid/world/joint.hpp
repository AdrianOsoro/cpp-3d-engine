// What holds two bodies together: a joint takes away some of the six ways in which one can move against the other.
//
//   kind     what is left                       its measure
//   ball     it turns every way, as a shoulder  radians: how far it is twisted about its own axis
//   hinge    it turns about one axis            radians
//   slider   it glides along one axis           metres
//   weld     nothing                            none
//   rope     all; only how far apart it ends    metres
//
// Where there is a measure it can have limits, a motor and a spring; a ball joint has no spring, and its motor is only a brake. A door is a hinge with limits, a wheel one with a motor, a rope has only an upper
// limit, a rod two that are the same, and a car's suspension is a slider with a spring.
//
// The load on joints travels from one to the next only a little in each step. So a chain with a heavy end stretches: put a rope beside it, from its first
// link to its last. And a beam of many welded boxes bends: three hold, 1.5 cm lower at the end; six hang down 22 cm. What should be stiff is one body.
#pragma once

#include <cstdint>
#include <limits>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"

namespace engine::rigid {

struct BodyId {
    std::uint32_t slot = UINT32_MAX, round = 0;
    friend bool operator==(BodyId, BodyId) = default;
};
struct JointId {
    std::uint32_t slot = UINT32_MAX, round = 0;
    friend bool operator==(JointId, JointId) = default;
};

enum class JointKind : std::uint8_t { ball, hinge, slider, weld, rope };

struct Motor {
    float speed = 0;       // radians or metres a second, of the second body against the first
    float strength = 0;    // newton metres or newtons, at most. With speed 0 it is a brake; with strength 0 there is none. A ball joint knows no speed
};
struct Spring {
    float hertz = 0;       // how often it would swing in a second. 0: there is none
    float damping = 0;     // 0: it swings for ever; 1: it just comes to rest without swinging
    float rest = 0;        // the measure at which it pulls no more
};

struct JointSetup {
    JointKind kind = JointKind::ball;
    BodyId a{}, b{};       // one of them must be able to move
    Place at{};            // the point that both share. Of a rope: its end on `a`
    Place end{};           // of a rope: its end on `b`
    Vec3 axis{0, 1, 0};    // of a hinge and of a slider; of a ball joint the way that the bone `b` points now
    // What the measure may be. Where the bodies are now it is 0; of a rope it is its length.
    float low = -std::numeric_limits<float>::infinity(), high = std::numeric_limits<float>::infinity();
    // Of a ball joint, for shoulders, hips and necks: its bone stays within a cone round `towards`, as `a` holds that. {}: round `axis`.
    float lean = std::numeric_limits<float>::infinity();  // half the cone's angle, radians
    Vec3 towards{};
    Motor motor{};
    Spring spring{};
    bool touch = false;    // may the two touch each other as well?
    // Newtons: if it has to pass on more, it is gone. A blow counts as if it lasted a sixtieth of a second, whenever in a step it falls and however long the steps are:
    // one of 1 newton second as 60 newtons.
    float breaks = std::numeric_limits<float>::infinity();
    // Newton metres: the same, measured the same way, for the turning that it passes on, also that of its motor, its spring and its limits. A rope passes on none.
    float breaks_turning = std::numeric_limits<float>::infinity();
};

}  // namespace engine::rigid
