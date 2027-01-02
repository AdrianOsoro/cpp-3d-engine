// A hull as the other one sees it, in rows of eight, and what can be asked of it. Only for hull_touch.cpp and hull_known.cpp.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "engine/base/rotation.hpp"
#include "engine/rigid/shapes/hull.hpp"

namespace engine::rigid::hulls {

inline constexpr std::size_t kLanes = 8;
inline constexpr float kNone = -std::numeric_limits<float>::infinity();
inline constexpr float kSideBySide = 1e-4f;  // the squared sine between two edges: with less, no direction across both can be told
constexpr std::size_t at(int i) { return static_cast<std::size_t>(i); }
inline std::size_t rows(int count) { return (at(count) + kLanes - 1) / kLanes * kLanes; }

struct Three {  // rows of x, y and z
    const float *x, *y, *z;
    Vec3 of(std::size_t i) const { return {x[i], y[i], z[i]}; }
};
template <std::size_t N>
struct Room {
    alignas(32) std::array<float, N> x, y, z;
    void put(std::size_t i, Vec3 v) { x[i] = v.x, y[i] = v.y, z[i] = v.z; }
    Three all() const { return {x.data(), y.data(), z.data()}; }
};

// A hull as `a` sees it. Its own numbers if it is `a`, else turned ones.
struct Side {
    const Hull* how;  // which edges and faces belong together
    Three corner, out;
    const float* limit;
    float inside;  // the radius of the ball round its middle that it holds
};
struct TurnedSide {
    Room<Hull::kRowOfCorners> corner;
    Room<Hull::kRowOfFaces> out;
    alignas(32) std::array<float, Hull::kRowOfFaces> limit;
};
inline constexpr std::size_t kRowOfEdges = (Hull::kMostEdges + kLanes - 1) / kLanes * kLanes;
// Once for each pair: what the sieve asks of an edge lies side by side, and not behind three numbers.
struct Edges {
    int count = 0;
    std::array<std::uint8_t, kRowOfEdges> name;  // its number in the hull
    Room<kRowOfEdges> left, right, along;  // the directions of its two faces, and its own, of length 1: left x right leads along it
};

inline const Hull& cube() {
    static const Hull one(std::vector<Vec3>{{-1, -1, -1}, {1, -1, -1}, {-1, 1, -1}, {1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {-1, 1, 1}, {1, 1, 1}});
    return one;
}

inline Side as_it_is(const Hull& h) {
    const auto c = h.corner_rows();
    const auto f = h.face_rows();
    return {&h, {c[0].data(), c[1].data(), c[2].data()}, {f[0].data(), f[1].data(), f[2].data()}, f[3].data(), std::ranges::min(f[3])};
}
inline Side stretched(Vec3 half, TurnedSide& room) {
    const Hull& h = cube();
    for (std::size_t i = 0; i < rows(h.corners()); ++i) {
        const auto c = h.corner_rows();
        room.corner.put(i, {c[0][i] * half.x, c[1][i] * half.y, c[2][i] * half.z});
    }
    for (std::size_t i = 0; i < rows(h.faces()); ++i) {
        const auto f = h.face_rows();
        room.out.put(i, {f[0][i], f[1][i], f[2][i]});
        room.limit[i] = std::abs(f[0][i]) * half.x + std::abs(f[1][i]) * half.y + std::abs(f[2][i]) * half.z;
    }
    return {&h, room.corner.all(), room.out.all(), room.limit.data(), std::min({half.x, half.y, half.z})};
}
inline void turn_rows(const Mat3& m, Vec3 shift, const Three& from, std::size_t count, float* x, float* y, float* z) {
    for (std::size_t i = 0; i < count; i += kLanes) {
        for (std::size_t k = i; k < i + kLanes; ++k) {
            const float vx = from.x[k], vy = from.y[k], vz = from.z[k];
            x[k] = m.row[0].x * vx + m.row[0].y * vy + m.row[0].z * vz + shift.x;
            y[k] = m.row[1].x * vx + m.row[1].y * vy + m.row[1].z * vz + shift.y;
            z[k] = m.row[2].x * vx + m.row[2].y * vy + m.row[2].z * vz + shift.z;
        }
    }
}
inline Side turned_side(const Hull& h, const Mat3& m, Vec3 shift, TurnedSide& room) {
    const Side is = as_it_is(h);
    turn_rows(m, shift, is.corner, rows(h.corners()), room.corner.x.data(), room.corner.y.data(), room.corner.z.data());
    turn_rows(m, {}, is.out, rows(h.faces()), room.out.x.data(), room.out.y.data(), room.out.z.data());
    for (std::size_t i = 0; i < rows(h.faces()); ++i) {
        room.limit[i] = is.limit[i] + room.out.x[i] * shift.x + room.out.y[i] * shift.y + room.out.z[i] * shift.z;
    }
    return {&h, room.corner.all(), room.out.all(), room.limit.data(), is.inside};
}
// Most edges can be left out. Each solid holds a ball round its middle, so along a direction there is no more room between the two than their middles are apart along
// it, less both radii. An edge is asked about directions between those of its two faces, and there the way to the other middle is at most `to_other` along the better
// one of the two, by the cosine of half the angle between them. It has to be more than `least`.
inline void unpack(const Side& s, Vec3 to_other, float least, Edges& e) {
    for (int i = 0; i < s.how->edges(); ++i) {
        const Hull::Edge one = s.how->edge(i);
        const Vec3 left = s.out.of(one.left), right = s.out.of(one.right), both = left + right;
        if (least >= 0 && std::max(dot(left, to_other), dot(right, to_other)) <= least * 0.5f * std::sqrt(dot(both, both))) {
            continue;
        }
        const Vec3 way = s.corner.of(one.to) - s.corner.of(one.from);
        const float is = length(way);
        const std::size_t k = at(e.count++);
        e.name[k] = static_cast<std::uint8_t>(i);
        e.left.put(k, left), e.right.put(k, right);
        e.along.put(k, is > 0 ? way * (1 / is) : Vec3{});  // one without length crosses nobody
    }
    for (std::size_t k = at(e.count); k < rows(e.count); ++k) {
        e.left.put(k, {}), e.right.put(k, {}), e.along.put(k, {});
    }
}

// The smallest dot(n, corner), eight corners at a time.
inline float lowest(const Three& corner, int count, Vec3 n) {
    std::array<float, kLanes> low;
    low.fill(std::numeric_limits<float>::infinity());
    for (std::size_t i = 0; i < rows(count); i += kLanes) {
        for (std::size_t k = 0; k < kLanes; ++k) {
            const float high = n.x * corner.x[i + k] + n.y * corner.y[i + k] + n.z * corner.z[i + k];
            low[k] = high < low[k] ? high : low[k];
        }
    }
    return std::ranges::min(low);
}

// How far the nearest corner of the other one is above a face, and above each of them. The second ends at the first that is farther than `reach`, and names it; else -1.
inline float gap_over(const Side& flat, std::size_t face, const Side& other) { return lowest(other.corner, other.how->corners(), flat.out.of(face)) - flat.limit[face]; }
inline int all_gaps(const Side& flat, const Side& other, float reach, std::array<float, Hull::kRowOfFaces>& gaps) {
    for (int f = 0; f < flat.how->faces(); ++f) {
        gaps[at(f)] = gap_over(flat, at(f), other);
        if (gaps[at(f)] > reach) {
            return f;
        }
    }
    return -1;
}

}  // namespace engine::rigid::hulls
