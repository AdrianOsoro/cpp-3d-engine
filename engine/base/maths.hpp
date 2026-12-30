// Directions and small distances are floats, places in the world are doubles. A float holds seven digits: 300 km from the
// middle it would move in steps of 3 cm, and everything would shake. So the eye's place is taken away first, in doubles,
// and only what is left goes on as floats.
#pragma once

#include <cmath>

namespace engine {

struct Vec3 {
    float x = 0, y = 0, z = 0;
    friend bool operator==(const Vec3&, const Vec3&) = default;
    friend constexpr Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend constexpr Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend constexpr Vec3 operator*(Vec3 a, float by) { return {a.x * by, a.y * by, a.z * by}; }
};
constexpr float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 unit(Vec3 a) { return a * (1 / std::sqrt(dot(a, a))); }

struct Place {
    double x = 0, y = 0, z = 0;
    friend bool operator==(const Place&, const Place&) = default;
    friend constexpr Vec3 operator-(Place a, Place b) {
        return {static_cast<float>(a.x - b.x), static_cast<float>(a.y - b.y), static_cast<float>(a.z - b.z)};
    }
    friend constexpr Place operator+(Place a, Vec3 b) { return {a.x + static_cast<double>(b.x), a.y + static_cast<double>(b.y), a.z + static_cast<double>(b.z)}; }
};

}  // namespace engine
