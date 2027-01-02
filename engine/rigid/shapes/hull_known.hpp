// What the last search of two hulls found. Most pairs lie nearly as they did a step ago, and then it need not be searched again.
#pragma once

#include <array>
#include <cstdint>

#include "engine/base/rotation.hpp"
#include "engine/rigid/shapes/touch.hpp"

namespace engine::rigid {

// The direction that won, or one that parts the two: of a face, or across an edge of each. And how far the others were behind, for no gap can grow by more than
// the two have moved against each other since: as long as the winner cannot have been overtaken by more than a margin, it is all that has to be asked. (That
// neighbouring steps are alike is an old help for separating axes: Gottschalk, "Collision Queries using Oriented Bounding Boxes", 2000, and Gregorius, GDC 2013.)
struct LastSearch {
    enum class Says : std::uint8_t { nothing, parts, leads };
    Says says = Says::nothing;
    bool edges = false, of_b = false;  // of_b: it is a face of b
    std::uint8_t one = 0, two = 0;     // the face; or an edge of a and one of b
    Quat turn;                         // how b lay as a saw it when all was searched
    Vec3 offset;
    std::array<std::uint32_t, 4> points{};  // the names of those four that were kept of more
    float faces = 0, most = 0;         // then no face had a larger gap than the first, and no direction at all a larger one than the second
};

// Whether that direction still parts them, by more than `reach`. Then a full search would say so too. `m`, `middle`: how b lies as a sees it. `a`: a box or a hull.
bool still_parts(const LastSearch& known, const Solid& a, const Hull& b, const Mat3& m, Vec3 middle, float reach);

// How large those two gaps can be by now. `far_a`, `far_b`: from their middles to their farthest corners.
struct AtMost {
    float faces, all;
};
AtMost at_most_now(const LastSearch& known, Quat turn, Vec3 middle, float far_a, float far_b);

// What rounding may add to a gap of two that are so large and so far apart.
float unsure_of(Vec3 middle, float far_a, float far_b);

}  // namespace engine::rigid
