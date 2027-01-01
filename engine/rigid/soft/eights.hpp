// Eight of a kind at once: numbers, vectors and tables, reckoned with like one. A processor does eight sums, and above all eight roots and divisions, in
// the time of one. Each lane gives to the last bit what the same formula gives with a float. What speaks of these goes by const&: how eight floats are
// handed over hangs on the processor that one builds for.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"

namespace engine::rigid {

inline constexpr std::size_t kLanes = 8;
using Which = std::array<std::uint32_t, kLanes>;  // eight places in a list

struct Eight {
    using Floats [[gnu::vector_size(kLanes * sizeof(float))]] = float;
    using Truths [[gnu::vector_size(kLanes * sizeof(float))]] = std::int32_t;  // of each lane all bits or none
    Floats of{};
    friend Eight operator+(const Eight& a, const Eight& b) { return {a.of + b.of}; }
    friend Eight operator-(const Eight& a, const Eight& b) { return {a.of - b.of}; }
    friend Eight operator*(const Eight& a, const Eight& b) { return {a.of * b.of}; }
    friend Eight operator/(const Eight& a, const Eight& b) { return {a.of / b.of}; }
};
inline Eight all_eight(float a) { return {Eight::Floats{a, a, a, a, a, a, a, a}}; }
inline Eight root(const Eight& a) {
    Eight out{};
    for (std::size_t k = 0; k < kLanes; ++k) {
        out.of[k] = a.of[k] < 0 ? 0 : std::sqrt(a.of[k]);  // without the question the compiler takes one root after another, each ready to report an error
    }
    return out;
}
inline Eight absolute(const Eight& a) {
    Eight out{};
    for (std::size_t k = 0; k < kLanes; ++k) {
        out.of[k] = std::abs(a.of[k]);
    }
    return out;
}

struct Eight3 {
    Eight x, y, z;
    friend Eight3 operator+(const Eight3& a, const Eight3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend Eight3 operator-(const Eight3& a, const Eight3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend Eight3 operator*(const Eight3& a, const Eight& by) { return {a.x * by, a.y * by, a.z * by}; }
};
inline Eight dot(const Eight3& a, const Eight3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Eight3 cross(const Eight3& a, const Eight3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Eight3 either(const Eight::Truths& which, const Eight3& yes, const Eight3& no) { return {{which ? yes.x.of : no.x.of}, {which ? yes.y.of : no.y.of}, {which ? yes.z.of : no.z.of}}; }
inline Eight length(const Eight3& a) { return root(dot(a, a)); }

struct Eight33 {
    std::array<Eight3, 3> row;
};
inline Eight33 operator*(const Eight33& a, const Eight33& b) {
    const auto line = [&](const Eight3& r) { return b.row[0] * r.x + b.row[1] * r.y + b.row[2] * r.z; };
    return {{line(a.row[0]), line(a.row[1]), line(a.row[2])}};
}
inline Eight33 flipped(const Eight33& m) { return {{Eight3{m.row[0].x, m.row[1].x, m.row[2].x}, Eight3{m.row[0].y, m.row[1].y, m.row[2].y}, Eight3{m.row[0].z, m.row[1].z, m.row[2].z}}}; }
inline Eight determinant(const Eight33& m) { return dot(m.row[0], cross(m.row[1], m.row[2])); }

inline Eight taken(const std::vector<float>& from, const Which& which) {
    Eight out{};
    for (std::size_t k = 0; k < kLanes; ++k) {
        out.of[k] = from[which[k]];
    }
    return out;
}
inline Eight3 taken(const std::vector<Vec3>& from, const Which& which) {
    Eight3 out{};
    for (std::size_t k = 0; k < kLanes; ++k) {
        const Vec3& v = from[which[k]];
        out.x.of[k] = v.x, out.y.of[k] = v.y, out.z.of[k] = v.z;
    }
    return out;
}
inline void give_back(const Eight3& what, std::vector<Vec3>& into, const Which& which) {
    for (std::size_t k = 0; k < kLanes; ++k) {
        into[which[k]] = {what.x.of[k], what.y.of[k], what.z.of[k]};
    }
}

// Things that each move a few points are solved one after another, and each sees what those before it did. But two that share no point change nothing for
// each other, so they may as well be done at once. This lays the things into rows of eight that share none, and of two that do share one the earlier
// always lies in an earlier row: so row by row comes out as one by one, to the last bit, also from the last to the first. A row that is not full names its
// first thing again in the lanes that are left: that one is then done twice and written twice, with the same result.
template <std::size_t kPoints>
std::vector<Which> rows_of_eight(std::span<const std::array<std::uint32_t, kPoints>> things, std::size_t points) {
    std::vector<Which> rows;
    std::vector<std::size_t> in_row;          // how many things each has
    std::vector<std::size_t> next(points);    // for each point the first row that may move it again
    std::size_t open = 0;                     // all rows before it are full
    for (std::size_t i = 0; i < things.size(); ++i) {
        std::size_t row = open;
        for (const std::uint32_t p : things[i]) {
            row = std::max(row, next[p]);
        }
        while (row < rows.size() && in_row[row] == kLanes) {
            ++row;
        }
        const auto name = static_cast<std::uint32_t>(i);
        if (row == rows.size()) {
            Which& fresh = rows.emplace_back();
            fresh.fill(name);
            in_row.push_back(0);
        }
        rows[row][in_row[row]++] = name;
        for (const std::uint32_t p : things[i]) {
            next[p] = row + 1;
        }
        while (open < rows.size() && in_row[open] == kLanes) {
            ++open;
        }
    }
    return rows;
}

}  // namespace engine::rigid
