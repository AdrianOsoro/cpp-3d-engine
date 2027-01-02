// Vectors of doubles for sums about shapes: a shape may lie anywhere a float can name, and squares of such numbers fit only a double.
#pragma once

#include <cmath>

#include "engine/base/maths.hpp"

namespace engine {

struct Exact3 {
    double x = 0, y = 0, z = 0;
    friend constexpr Exact3 operator+(Exact3 a, Exact3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend constexpr Exact3 operator-(Exact3 a, Exact3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend constexpr Exact3 operator*(Exact3 a, double by) { return {a.x * by, a.y * by, a.z * by}; }
};
constexpr double dot(Exact3 a, Exact3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Exact3 cross(Exact3 a, Exact3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(Exact3 a) { return std::sqrt(dot(a, a)); }
constexpr Exact3 exact(Vec3 a) { return {static_cast<double>(a.x), static_cast<double>(a.y), static_cast<double>(a.z)}; }
// Of length 1, or `otherwise` if it has no length.
inline Exact3 unit_or(Exact3 a, Exact3 otherwise) {
    const double size = length(a);
    return size > 0 ? a * (1 / size) : otherwise;
}

}  // namespace engine
