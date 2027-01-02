// A car made in code, for tests and measurements that may not use anybody's model: paint with gaps round its doors, glass, chrome rings, wheels with many spokes and small bolts.
// Some hundred thousand triangles, so that fewer of them pay.
#pragma once

#include <cmath>
#include <numbers>
#include <vector>

#include "engine/view/shape.hpp"

namespace made_car {

using engine::Shape;
using engine::Surface;
using engine::Vec3;

struct Part {
    Shape shape;
    Surface surface;
};
struct Car {
    std::vector<Part> parts;  // all in the same place, as those of a model from a file
};

inline void add(Shape& to, const Shape& from, Vec3 at, Vec3 size = {1, 1, 1}) {
    const auto first = static_cast<std::uint32_t>(to.corners.size());
    for (engine::ShapeCorner corner : from.corners) {
        corner.at = {corner.at.x * size.x + at.x, corner.at.y * size.y + at.y, corner.at.z * size.z + at.z};
        corner.normal = engine::unit(Vec3{corner.normal.x / size.x, corner.normal.y / size.y, corner.normal.z / size.z});
        to.corners.push_back(corner);
    }
    for (const std::uint32_t corner : from.triangles) {
        to.triangles.push_back(corner + first);
    }
}
inline Shape upright(Shape of) {  // a ring that lay flat stands across the car
    for (engine::ShapeCorner& corner : of.corners) {
        corner.at = {-corner.at.y, corner.at.x, corner.at.z};
        corner.normal = {-corner.normal.y, corner.normal.x, corner.normal.z};
        corner.along = {-corner.along[1], corner.along[0], corner.along[2], corner.along[3]};
    }
    return of;
}

// `fine`: 1 is as above; less is fewer triangles, for tests that only ask whether it works.
inline Car car(float fine = 1) {
    constexpr float kTurn = 2 * std::numbers::pi_v<float>;
    const auto parts = [&](int many) { return std::max(8, static_cast<int>(static_cast<float>(many) * fine) / 4 * 4); };
    // The body: a rounded box that is pressed in along two lines on each side, where its doors end.
    const Shape body = engine::bent(parts(480), parts(240), [&](float round, float down) {
        const float angle = round * kTurn, high = std::cos(down * kTurn / 2), flat = std::pow(std::max(1 - high * high * high * high, 0.0F), 0.3F);
        const auto square = [](float v) { return std::copysign(std::pow(std::abs(v), 0.35F), v); };
        const float z = 2.2F * square(std::sin(angle)) * flat, gap = 0.008F * (std::exp(-std::pow((z - 0.9F) / 0.006F, 2.0F)) + std::exp(-std::pow((z + 0.3F) / 0.006F, 2.0F)));
        return Vec3{(0.9F - gap) * square(std::cos(angle)) * flat, 0.75F + 0.4F * high, z};
    });
    const Shape cabin = engine::bent(parts(200), parts(100), [&](float round, float down) {
        const float angle = round * kTurn, high = std::cos(down * kTurn / 2), flat = std::pow(std::max(1 - high * high * high * high, 0.0F), 0.3F);
        const auto square = [](float v) { return std::copysign(std::pow(std::abs(v), 0.4F), v); };
        return Vec3{0.75F * square(std::cos(angle)) * flat * (1 - 0.15F * high), 1.25F + 0.35F * high, 0.2F + 1.1F * square(std::sin(angle)) * flat * (1 - 0.2F * high)};
    });
    Shape tyres, chrome;
    for (const float x : {-0.85F, 0.85F}) {
        for (const float z : {-1.35F, 1.35F}) {
            add(tyres, upright(engine::ring(0.27F, 0.09F, parts(96), parts(32))), {x, 0.36F, z});
            add(chrome, upright(engine::ring(0.17F, 0.02F, parts(96), parts(16))), {x, 0.36F, z});
            for (int i = 0; i < 10; ++i) {
                const float angle = kTurn * static_cast<float>(i) / 10, far = 0.09F;
                add(chrome, engine::ball(parts(24)), {x, 0.36F + far * std::sin(angle), z + far * std::cos(angle)}, {0.015F, 0.09F * std::abs(std::sin(angle)) + 0.01F, 0.09F * std::abs(std::cos(angle)) + 0.01F});
                add(chrome, engine::ball(parts(12)), {x * 1.03F, 0.36F + 0.05F * std::sin(angle), z + 0.05F * std::cos(angle)}, {0.01F, 0.01F, 0.01F});
            }
        }
    }
    for (int i = 0; i < 12; ++i) {  // the grille
        add(chrome, engine::rounded_box({0.55F, 0.008F, 0.02F}, 0.006F, 8), {0, 0.6F + 0.025F * static_cast<float>(i), -2.2F});
    }
    Car out;
    out.parts.push_back({body, {.red = 0.35F, .green = 0.02F, .blue = 0.03F, .rough = 0.5F, .varnish = 1}});
    out.parts.push_back({cabin, {.red = 0.05F, .green = 0.06F, .blue = 0.07F, .rough = 0.05F, .clear = 0.5F}});
    out.parts.push_back({tyres, {.red = 0.03F, .green = 0.03F, .blue = 0.03F, .rough = 0.85F}});
    out.parts.push_back({chrome, {.red = 0.8F, .green = 0.8F, .blue = 0.82F, .rough = 0.12F, .metal = 1}});
    return out;
}

}  // namespace made_car
