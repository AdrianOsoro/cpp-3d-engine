// Small sums with three colours at once.
#pragma once

#include <algorithm>

#include "engine/base/maths.hpp"

namespace engine::still {

inline constexpr Vec3 kWhole{1, 1, 1};

constexpr Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
constexpr Vec3 over(Vec3 a, Vec3 b) { return {b.x > 0 ? a.x / b.x : 0, b.y > 0 ? a.y / b.y : 0, b.z > 0 ? a.z / b.z : 0}; }  // 0 where there is nothing to divide by
constexpr Vec3 mixed(Vec3 a, Vec3 b, float part) { return a * (1 - part) + b * part; }
constexpr Vec3 least(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
constexpr float most(Vec3 v) { return std::max({v.x, v.y, v.z}); }
constexpr float mean(Vec3 v) { return (v.x + v.y + v.z) / 3; }
constexpr float brightness(Vec3 v) { return 0.2126F * v.x + 0.7152F * v.y + 0.0722F * v.z; }
constexpr bool is_dark(Vec3 v) { return v.x <= 0 && v.y <= 0 && v.z <= 0; }

}  // namespace engine::still
