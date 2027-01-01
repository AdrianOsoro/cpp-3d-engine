// Turning in any direction. "Which way" and "how far up" are enough for a walker; a crate that tumbles needs more.
//
// A turn is kept as a quaternion: four numbers, x y z = the axis it turns about, times sin(half the angle), and w = cos(half the
// angle). Compared with three angles it has no direction in which it gets stuck, two turns are joined with 16 multiplications,
// and rounding is cured by making its length 1 again. The same turn has two quaternions, q and -q; between() knows that.
//
// Everything follows the right hand: thumb along the axis, the fingers show the way. a * b means: first b, then a.
#pragma once

#include <array>
#include <cmath>

#include "engine/base/maths.hpp"
#include "engine/base/trig.hpp"

namespace engine {

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;  // no turn at all
    friend constexpr bool operator==(const Quat&, const Quat&) = default;
    friend constexpr Quat operator*(Quat a, Quat b) {
        return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
    }
};
constexpr float dot(Quat a, Quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
// The turn back. Right only for quaternions of length 1, and all of ours are.
constexpr Quat back(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
// Length 1 again, after many turns were joined.
inline Quat evened(Quat q) {
    const float by = 1 / std::sqrt(dot(q, q));
    return {q.x * by, q.y * by, q.z * by, q.w * by};
}
// `axis` has length 1.
inline Quat turn_about(Vec3 axis, float radians) {
    const float s = trig::sin(radians / 2);
    return {axis.x * s, axis.y * s, axis.z * s, trig::cos(radians / 2)};
}
// v + 2w(q x v) + 2 q x (q x v): the same as q * v * back(q), with half the work.
constexpr Vec3 turned(Quat q, Vec3 v) {
    const Vec3 axis{q.x, q.y, q.z};
    const Vec3 twice = cross(axis, v) * 2;
    return v + twice * q.w + cross(axis, twice);
}
// The shortest turn that takes the direction of a to that of b, however long both are.
inline Quat turn_from_to(Vec3 a, Vec3 b) {
    const float both = std::sqrt(dot(a, a) * dot(b, b)), along = dot(a, b);
    if (!(both > 1e-12F)) {
        return {};
    }
    if (along < both * -0.99999F) {  // right round: about any axis across
        const Vec3 other = std::abs(a.x) < std::abs(a.y) ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        return turn_about(unit(cross(a, other)), 3.14159265F);
    }
    const Vec3 axis = cross(a, b);
    return evened({axis.x, axis.y, axis.z, both + along});
}
// For what stands or walks: with turn 0 it looks north (-z), with a quarter turn east (+x), and tilt lifts the front.
inline Quat looking(float turn, float tilt) { return turn_about({0, 1, 0}, -turn) * turn_about({1, 0, 0}, tilt); }

// `part` is 0 at a and 1 at b: at an even speed, about one axis, the shorter way round ("slerp").
inline Quat between(Quat a, Quat b, float part) {
    float along = dot(a, b);
    if (along < 0) {  // -b is the same turn as b, and nearer
        b = {-b.x, -b.y, -b.z, -b.w};
        along = -along;
    }
    float of_a = 1 - part, of_b = part;
    if (along < 0.9995f) {  // nearer than that the straight line is as good, and sin(angle) would be too small to divide by
        const float angle = trig::acos(along), by = 1 / trig::sin(angle);
        of_a = trig::sin(of_a * angle) * by;
        of_b = trig::sin(of_b * angle) * by;
    }
    return evened(Quat{a.x * of_a + b.x * of_b, a.y * of_a + b.y * of_b, a.z * of_a + b.z * of_b, a.w * of_a + b.w * of_b});
}

// Three rows. For turning many points at once, and for how hard a body is to spin about each axis (its inertia).
struct Mat3 {
    std::array<Vec3, 3> row{Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}};
    friend constexpr Vec3 operator*(const Mat3& m, Vec3 v) { return {dot(m.row[0], v), dot(m.row[1], v), dot(m.row[2], v)}; }
    friend constexpr Mat3 operator*(const Mat3& a, const Mat3& b) {
        const auto line = [&](Vec3 r) { return b.row[0] * r.x + b.row[1] * r.y + b.row[2] * r.z; };
        return {{line(a.row[0]), line(a.row[1]), line(a.row[2])}};
    }
};
constexpr Mat3 flipped(const Mat3& m) {  // rows become columns: for a turn that is the turn back
    return {{Vec3{m.row[0].x, m.row[1].x, m.row[2].x}, Vec3{m.row[0].y, m.row[1].y, m.row[2].y}, Vec3{m.row[0].z, m.row[1].z, m.row[2].z}}};
}
constexpr Mat3 scaling(Vec3 by) { return {{Vec3{by.x, 0, 0}, Vec3{0, by.y, 0}, Vec3{0, 0, by.z}}}; }
constexpr Mat3 matrix(Quat q) {
    const float x = 2 * q.x, y = 2 * q.y, z = 2 * q.z;
    return {{Vec3{1 - y * q.y - z * q.z, x * q.y - z * q.w, x * q.z + y * q.w}, Vec3{x * q.y + z * q.w, 1 - x * q.x - z * q.z, y * q.z - x * q.w},
             Vec3{x * q.z - y * q.w, y * q.z + x * q.w, 1 - x * q.x - y * q.y}}};
}
// The way back from it: of a table whose rows and columns stand square to each other and have length 1.
inline Quat turn_of(const Mat3& m) {
    const float xx = m.row[0].x, yy = m.row[1].y, zz = m.row[2].z;
    // Begins with the largest of the four, or the others would come from the difference of two that are almost the same.
    if (xx + yy + zz > 0) {
        return evened({m.row[2].y - m.row[1].z, m.row[0].z - m.row[2].x, m.row[1].x - m.row[0].y, 1 + xx + yy + zz});
    }
    if (xx > yy && xx > zz) {
        return evened({1 + xx - yy - zz, m.row[0].y + m.row[1].x, m.row[0].z + m.row[2].x, m.row[2].y - m.row[1].z});
    }
    if (yy > zz) {
        return evened({m.row[0].y + m.row[1].x, 1 + yy - xx - zz, m.row[1].z + m.row[2].y, m.row[0].z - m.row[2].x});
    }
    return evened({m.row[0].z + m.row[2].x, m.row[1].z + m.row[2].y, 1 + zz - xx - yy, m.row[1].x - m.row[0].y});
}
constexpr float determinant(const Mat3& m) { return dot(m.row[0], cross(m.row[1], m.row[2])); }
// Of any matrix whose determinant is not 0.
constexpr Mat3 inverse(const Mat3& m) {
    const float by = 1 / determinant(m);
    return flipped({{cross(m.row[1], m.row[2]) * by, cross(m.row[2], m.row[0]) * by, cross(m.row[0], m.row[1]) * by}});
}

// Where one thing is as seen from another one near by: a wheel from its car. Turned first, then shifted.
struct Local {
    Vec3 at;
    Quat turn;
    constexpr Vec3 put(Vec3 v) const { return at + turned(turn, v); }
    friend constexpr Local operator*(const Local& outer, const Local& inner) { return {outer.put(inner.at), outer.turn * inner.turn}; }
};
constexpr Local inverse(const Local& l) { return {turned(back(l.turn), Vec3{} - l.at), back(l.turn)}; }

// Where a thing is in the world. It has no inverse on purpose: the world's middle seen from 300 km away would be wrong by
// centimetres. What one needs is where things are to each other, and seen_from() takes the difference in doubles first.
struct Transform {
    Place at;
    Quat turn;
    constexpr Place put(Vec3 v) const { return at + turned(turn, v); }
    friend constexpr Transform operator*(const Transform& parent, const Local& child) { return {parent.put(child.at), parent.turn * child.turn}; }
};
constexpr Local seen_from(const Transform& from, const Transform& what) {
    return {turned(back(from.turn), what.at - from.at), back(from.turn) * what.turn};
}
inline Transform between(const Transform& before, const Transform& now, float part) {
    const auto p = static_cast<double>(part);
    const auto mix = [&](double a, double b) { return a + (b - a) * p; };
    return {{mix(before.at.x, now.at.x), mix(before.at.y, now.at.y), mix(before.at.z, now.at.z)}, between(before.turn, now.turn, part)};
}

// Turns and shifts: x' = row[0] * x + row[1] * y + row[2] * z + row[3], then y' and z' with the next rows. So a graphics
// card wants it too. Shifts count from the eye.
struct Placement {
    std::array<float, 12> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    Vec3 turned(Vec3 v) const { return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[4] * v.x + m[5] * v.y + m[6] * v.z, m[8] * v.x + m[9] * v.y + m[10] * v.z}; }
    Vec3 put(Vec3 v) const { return turned(v) + Vec3{m[3], m[7], m[11]}; }
    friend bool operator==(const Placement&, const Placement&) = default;
};
static_assert(sizeof(Placement) == 48);
constexpr Placement placement(const Local& l) {
    const Mat3 r = matrix(l.turn);
    return {{r.row[0].x, r.row[0].y, r.row[0].z, l.at.x, r.row[1].x, r.row[1].y, r.row[1].z, l.at.y, r.row[2].x, r.row[2].y, r.row[2].z, l.at.z}};
}
// As the card draws it, counted from the eye.
constexpr Placement placement(const Transform& t, Place eye) { return placement(Local{t.at - eye, t.turn}); }

}  // namespace engine
