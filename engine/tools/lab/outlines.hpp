// Rigid bodies as outlines, until the graphics card can draw turned boxes (step D). Only edges that the eye could see are drawn. What
// sleeps is darker.
#pragma once

#include <cmath>
#include <numbers>

#include "engine/app/game.hpp"
#include "engine/base/rotation.hpp"
#include "engine/rigid/world.hpp"

namespace lab {

inline void draw_box(engine::Picture& picture, const engine::Transform& at, engine::Vec3 half, engine::Colour colour) {
    const engine::Vec3 eye = turned(back(at.turn), picture.camera.eye - at.at);  // as the box sees it
    const auto seen = [&](int axis, float side) { return (axis == 0 ? eye.x * side - half.x : axis == 1 ? eye.y * side - half.y : eye.z * side - half.z) > 0; };
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        for (const float su : {-1.0F, 1.0F}) {
            for (const float sv : {-1.0F, 1.0F}) {
                if (seen(u, su) || seen(v, sv)) {  // an edge belongs to two faces
                    const auto corner = [&](float along) {
                        const auto side = [&](int k) { return k == axis ? along : k == u ? su : sv; };
                        return at.put({half.x * side(0), half.y * side(1), half.z * side(2)});
                    };
                    picture.lines.line(corner(-1), corner(1), colour);
                }
            }
        }
    }
}
inline void draw_ball(engine::Picture& picture, const engine::Transform& at, float radius, engine::Colour colour) {
    constexpr int kParts = 32;
    for (int circle = 0; circle < 6; ++circle) {  // six circles through its poles, so that one sees it roll
        const engine::Quat turn = engine::turn_about({0, 1, 0}, static_cast<float>(circle) * std::numbers::pi_v<float> / 6);
        engine::Place last;
        for (int i = 0; i <= kParts; ++i) {
            const float angle = 2 * std::numbers::pi_v<float> * static_cast<float>(i) / kParts;
            const engine::Place next = at.put(turned(turn, {radius * std::cos(angle), radius * std::sin(angle), 0}));
            if (i > 0) {
                picture.lines.line(last, next, colour);
            }
            last = next;
        }
    }
}

inline void draw_body(engine::Picture& picture, const engine::rigid::Solid& solid, const engine::Transform& at, engine::Colour colour, bool asleep) {
    const auto half = [](std::uint8_t c) { return static_cast<std::uint8_t>(c / 2); };
    const engine::Colour now = asleep ? engine::Colour{half(colour.red), half(colour.green), half(colour.blue)} : colour;
    solid.shape == engine::rigid::Shape::ball ? draw_ball(picture, at, solid.half.x, now) : draw_box(picture, at, solid.half, now);
}

}  // namespace lab
