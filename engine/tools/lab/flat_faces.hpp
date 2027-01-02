// A hull as it is seen: every face flat and every edge sharp.
#pragma once

#include <cstddef>
#include <cstdint>

#include "engine/base/maths.hpp"
#include "engine/rigid/shapes/hull.hpp"
#include "engine/view/shape.hpp"

namespace lab {

// Each face has corners of its own, which all look where the face looks. A picture lies flat on each, one metre of it on one metre.
inline engine::Shape flat_faces(const engine::rigid::Hull& hull) {
    engine::Shape out;
    for (int f = 0; f < hull.faces(); ++f) {
        const auto round = hull.round(f);
        const engine::Vec3 normal = hull.out(f), right = engine::unit(hull.corner(round[1]) - hull.corner(round[0])), down = engine::cross(right, normal);
        const auto first = static_cast<std::uint32_t>(out.corners.size());
        for (const std::uint8_t c : round) {
            const engine::Vec3 at = hull.corner(c);
            out.corners.push_back({.at = at, .normal = normal, .texture = {engine::dot(at, right), engine::dot(at, down)}, .along = {right.x, right.y, right.z, -1}});
        }
        for (std::uint32_t k = 2; k < round.size(); ++k) {
            for (const std::uint32_t corner : {0U, k - 1, k}) {
                out.triangles.push_back(first + corner);
            }
        }
    }
    return out;
}

}  // namespace lab
