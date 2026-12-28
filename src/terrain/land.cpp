#include "terrain/land.hpp"

#include <algorithm>
#include <cmath>

#include "core/noise.hpp"

namespace {

// Distance outside a rounded rectangle; negative inside.
double rectangle_distance(double x, double z, double x0, double z0, double x1, double z1, double radius) {
    const double qx = std::max(x0 + radius - x, x - (x1 - radius));
    const double qz = std::max(z0 + radius - z, z - (z1 - radius));
    return std::hypot(std::max(qx, 0.0), std::max(qz, 0.0)) + std::min(std::max(qx, qz), 0.0) - radius;
}

constexpr double shore_z = 440;

// Turns the slow continental noise into a height above the sea: deep ocean, shelf, coast, plains.
double sea_offset(double continent) {
    if (continent < 0.42) {
        return lerp(-30, -7, smoothstep(0.25, 0.42, continent));
    }
    return lerp(-7, 26, smoothstep(0.42, 0.62, continent));
}

}  // namespace

Land::Land(std::uint64_t seed) : seed_(stream_seed(seed, "land")) {
    constexpr std::array<RiverPoint, 14> course{{{398, -80, 172}, {392, 8, 168}, {385, 70, 162}, {376, 96, 158},
                                                 {373, 101, 136}, {358, 148, 131}, {351, 165, 126}, {348, 169, 114},
                                                 {338, 215, 110}, {330, 255, 101}, {324, 300, 92}, {322, 345, 83},
                                                 {325, 390, 73}, {322, 432, 63}}};
    // Subdivide and bend it a little, so it does not run in straight lines.
    for (std::size_t i = 0; i + 1 < course.size(); ++i) {
        const RiverPoint& a = course[i];
        const RiverPoint& b = course[i + 1];
        const int pieces = std::max(1, static_cast<int>(std::hypot(b.x - a.x, b.z - a.z) / 4));
        for (int k = 0; k < pieces; ++k) {
            const double t = static_cast<double>(k) / pieces;
            const double z = lerp(a.z, b.z, t);
            const double bend = 9 * (noise2(seed_ ^ 0x21, z / 34, 0) - 0.5);
            river_.push_back({lerp(a.x, b.x, smooth(t) * 0.4 + t * 0.6) + bend, z, lerp(a.level, b.level, t)});
        }
    }
    river_.push_back({322, 470, 63});
}

double Land::height(double x, double z) const {
    const double weight = smoothstep(640, 370, std::hypot(x - 256, z - 256));
    if (weight <= 0) {
        return wilderness(x, z);
    }
    if (weight >= 1) {
        return capital(x, z);
    }
    return lerp(wilderness(x, z), capital(x, z), weight);
}

double Land::capital(double x, double z) const {
    const double rough = fbm2(seed_ ^ 0x1, x / 70, z / 70, 4) - 0.5;
    const double fine = fbm2(seed_ ^ 0x2, x / 14, z / 14, 2) - 0.5;
    // The quay is straight; the coast on either side wanders.
    const double outside = smoothstep(60, 0, x) + smoothstep(445, 510, x);
    const double shore = shore_z + outside * 60 * (fbm2(seed_ ^ 0x3, x / 60, 7, 3) - 0.35);
    if (z > shore) {
        const double out = z - shore;
        return 62 - std::min(26.0, 5 * (1 - outside) + out * 0.42) + 6 * rough;
    }
    // The city's slope, in soft terraces.
    double inland = shore - z;
    double h = 65 + std::min(inland, 262.0) * 0.25 + 9 * rough * smoothstep(0, 60, inland);
    constexpr double step = 9;
    const double part = h / step - std::floor(h / step);
    h = lerp(h, step * (std::floor(h / step) + smoothstep(0.3, 0.95, part)), 0.55);
    // Behind it, the mountain with ridges.
    const double behind = std::max(0.0, 182 - z);
    const double ridge = 1 - std::abs(2 * fbm2(seed_ ^ 0x4, x / 95, z / 95, 4) - 1) * 2.2;
    const double sides = std::min(1.0, std::abs(x - 256) / 150);
    h += behind * 0.2 + smoothstep(0, 90, behind) * (22 * ridge * (0.5 + sides) + 16 * fine);
    h += outside * smoothstep(0, 120, inland) * 14 * ridge;
    // The castle's rock: a flat top with a cliff round it.
    const double edge = rectangle_distance(x, z, 196, 30, 316, 148, 24) + 9 * rough + 5 * fine;
    // Its flanks break into cliffs: benches of varying height with steep faces between them, and crags standing out. The
    // road up to the castle needs gentler ground, so they keep away from its rock.
    const double wild = smoothstep(12, 60, behind) * smoothstep(26, 60, edge);
    if (wild > 0) {
        const double bench = 13 + 6 * fbm2(seed_ ^ 0x5, x / 80, z / 80, 2);
        const double shifted = h + 10 * fbm2(seed_ ^ 0x6, x / 45, z / 45, 3);
        const double rise = shifted / bench - std::floor(shifted / bench);
        const double stepped = h + bench * (smoothstep(0.62, 0.86, rise) - rise);
        h = lerp(h, stepped, wild * smoothstep(0.38, 0.6, fbm2(seed_ ^ 0x7, x / 70, z / 70, 3)));
        h += wild * 13 * smoothstep(0.6, 0.68, fbm2(seed_ ^ 0x8, x / 24, z / 24, 3));
    }
    const double rock = smoothstep(24, 1, edge);
    h = lerp(h, 172, rock);
    return h + 2.0 * fine * smoothstep(0, 30, inland) * (1 - rock);
}

double Land::wilderness(double x, double z) const {
    const double continent = fbm2(seed_ ^ 0x11, x / 1100, z / 1100, 4);
    const double hills = fbm2(seed_ ^ 0x12, x / 180, z / 180, 5);
    const double ridge = 1 - std::abs(2 * fbm2(seed_ ^ 0x13, x / 420, z / 420, 5) - 1);
    const double highland = smoothstep(0.52, 0.72, fbm2(seed_ ^ 0x14, x / 900, z / 900, 3));
    double h = sea_offset(continent);
    h += (hills - 0.45) * lerp(14, 34, highland) * smoothstep(-6, 12, h);
    h += highland * smoothstep(0.55, 1.0, ridge) * 105 * smoothstep(0, 18, h);
    return std::min(63 + h, 262.0);
}

RiverHere Land::river(double x, double z) const {
    RiverHere here;
    if (x < 240 || x > 480 || z > 475) {
        return here;
    }
    for (std::size_t i = 0; i + 1 < river_.size(); ++i) {
        const RiverPoint& a = river_[i];
        const RiverPoint& b = river_[i + 1];
        const double ax = b.x - a.x;
        const double az = b.z - a.z;
        const double t = clamp01(((x - a.x) * ax + (z - a.z) * az) / (ax * ax + az * az));
        const double distance = std::hypot(x - (a.x + ax * t), z - (a.z + az * t));
        if (distance < here.distance) {
            here.distance = distance;
            const double level = lerp(a.level, b.level, t);
            // In town the river steps down over low weirs.
            here.level = level < 112 ? 63 + 3 * static_cast<int>(std::floor((level - 63) / 3)) : static_cast<int>(level);
            here.half_width = 5.5 + 1.5 * noise2(seed_ ^ 0x22, z / 20, 3) + 4 * smoothstep(405, 440, z);
        }
    }
    return here;
}
