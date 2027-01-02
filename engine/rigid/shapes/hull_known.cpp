// One direction is asked about in the numbers of each hull's own, so nothing but the direction has to be turned.
#include "engine/rigid/shapes/hull_known.hpp"

#include <algorithm>
#include <cmath>

#include "engine/rigid/shapes/hull_side.hpp"

namespace engine::rigid {

using namespace hulls;

namespace {

Vec3 back_by(const Mat3& m, Vec3 v) { return m.row[0] * v.x + m.row[1] * v.y + m.row[2] * v.z; }  // what the matrix turns to v
Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
float lowest(const Hull& h, Vec3 n) { return hulls::lowest(as_it_is(h).corner, h.corners(), n); }
float across(Vec3 half, Vec3 n) { return std::abs(n.x) * half.x + std::abs(n.y) * half.y + std::abs(n.z) * half.z; }

}  // namespace

float unsure_of(Vec3 middle, float far_a, float far_b) { return 2e-6f * (far_a + far_b + length(middle)); }

// As a sees it each point of b has moved by so much, and along any direction that stays as it is the gap grows by no more: that is enough for the largest of all. A
// face of b turns with b, and for it the corners of a have moved: of a floor that is large they are far away, so the other bound may be the better one.
AtMost at_most_now(const LastSearch& known, Quat turn, Vec3 middle, float far_a, float far_b) {
    const Quat by = turn * back(known.turn);
    const float shifted = length(middle - known.offset), turned = 2 * length(Vec3{by.x, by.y, by.z});
    const float all = known.most + shifted + turned * far_b;
    return {std::min(known.faces + shifted + turned * std::max(far_b, far_a + length(middle)), all), all};
}

bool still_parts(const LastSearch& known, const Solid& a, const Hull& b, const Mat3& m, Vec3 middle, float reach) {
    const bool box = a.shape == Shape::box;
    const Hull& how = box ? cube() : *a.hull;
    const Vec3 size = box ? a.half : Vec3{1, 1, 1};
    const float enough = reach + unsure_of(middle, box ? length(a.half) : how.reach(), b.reach());
    if (!known.edges && known.of_b) {
        const Vec3 own = b.out(known.one), n = m * own;
        return (box ? -across(a.half, n) : lowest(how, n)) - b.limit(known.one) - dot(n, middle) > enough;
    }
    if (!known.edges) {
        const Vec3 n = how.out(known.one);
        return lowest(b, back_by(m, n)) + dot(n, middle) - (box ? across(a.half, n) : how.limit(known.one)) > enough;
    }
    const Hull::Edge one = how.edge(known.one), two = b.edge(known.two);
    const Vec3 a0 = times(how.corner(one.from), size), b0 = b.corner(two.from);
    const Vec3 both = cross(unit(times(how.corner(one.to), size) - a0), m * unit(b.corner(two.to) - b0));
    const float squared = dot(both, both);
    if (squared < kSideBySide) {
        return false;
    }
    const Vec3 n = both * ((dot(both, how.out(one.left) + how.out(one.right)) < 0 ? -1.0f : 1.0f) / std::sqrt(squared)), in_b = back_by(m, n);
    const float shift = dot(n, middle), ends = box ? across(a.half, n) : -lowest(how, Vec3{} - n), begins = lowest(b, in_b) + shift;
    // Only if the two edges are what sticks out farthest: else a full search would not ask about them.
    return begins - ends > enough && dot(in_b, b0) + shift - begins < enough - reach && ends - dot(n, a0) < enough - reach;
}

}  // namespace engine::rigid
