// Measuring along the lines of runways, racetracks and circuits.
#pragma once

#include <algorithm>
#include <cmath>

#include "core/world.hpp"
#include "real/shapes.hpp"
#include "real/tile.hpp"

namespace real {

struct OnLine {
    double off = 1e9, along = 0, side = 0;  // from the line, from its first point, and to the right of it
    Metres at{};
};
inline OnLine on_line(const Line& line, double x, double z) {
    OnLine best;
    double before = 0;
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const Metres a = line[i], b = line[i + 1];
        const double ax = b.x - a.x, az = b.z - a.z, length = std::hypot(ax, az);
        const double t = length > 0 ? std::clamp(((x - a.x) * ax + (z - a.z) * az) / (length * length), 0.0, 1.0) : 0;
        if (const double off = std::hypot(x - a.x - t * ax, z - a.z - t * az); off < best.off) {
            best = {off, before + t * length, length > 0 ? ((z - a.z) * ax - (x - a.x) * az) / length : 0, {a.x + t * ax, a.z + t * az}};
        }
        before += length;
    }
    return best;
}
inline Metres place_at(const Line& line, double along) {
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const double length = distance(line[i], line[i + 1]);
        if (along <= length || i + 2 == line.size()) {
            const double t = length > 0 ? std::clamp(along / length, 0.0, 1.0) : 0;
            return {line[i].x + (line[i + 1].x - line[i].x) * t, line[i].z + (line[i + 1].z - line[i].z) * t};
        }
        along -= length;
    }
    return line.front();
}

inline bool reaches(const World& w, const Line& line, double around) {
    double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
    for (const Metres p : line) {
        x0 = std::min(x0, p.x), z0 = std::min(z0, p.z), x1 = std::max(x1, p.x), z1 = std::max(z1, p.z);
    }
    return x1 + around > w.x0() && x0 - around < w.x0() + region_size && z1 + around > w.z0() && z0 - around < w.z0() + region_size;
}

}  // namespace real
