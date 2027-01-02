#include "engine/draw/probe_lines.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

namespace engine {

namespace {

constexpr Colour kFine{255, 255, 255, 255}, kCoarse{140, 140, 140, 255}, kDead{110, 0, 0, 255}, kWall{255, 150, 30, 255};

Colour shown(Vec3 light) {
    const auto part = [](float x) { return static_cast<std::uint8_t>(255 * std::pow(std::clamp(x, 0.0F, 1.0F), 1 / 2.2F)); };
    return {part(light.x), part(light.y), part(light.z), 255};
}

void draw_grid(DebugLines& lines, const ProbeBox& box, std::span<const Probe> probes, const ProbeLinesRules& rules, Colour edges) {
    const auto place = [&](int x, int y, int z) { return box.low + Vec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)} * box.apart; };
    if (rules.grids) {
        lines.box(box.low, place(box.counts.x - 1, box.counts.y - 1, box.counts.z - 1), edges);
    }
    for (std::size_t i = 0; i < probes.size() && rules.probes; ++i) {
        const auto x = static_cast<std::size_t>(box.counts.x), z = static_cast<std::size_t>(box.counts.z);
        Vec3 light{};
        for (const Vec3 side : probes[i].light) {
            light = light + side * (rules.bright / 6);
        }
        const bool counts = probes[i].counts > 0;
        lines.cross(place(static_cast<int>(i % x), static_cast<int>(i / (x * z)), static_cast<int>(i / x % z)), static_cast<double>(box.apart) * (counts ? 0.1 : 0.04), counts ? shown(light) : kDead);
    }
}

// What of a plane lies within a cube of the grid, from edge to edge of it.
void draw_plane(DebugLines& lines, const ProbeBox& box, Int3 cube, const ProbeWalls::Cut& cut) {
    const auto corner = [](std::size_t k) { return Vec3{static_cast<float>(k & 1), static_cast<float>(k >> 1 & 1), static_cast<float>(k >> 2)}; };
    for (std::size_t side = 0; side < 6; ++side) {  // on each face of the cube it is one line at most
        const std::size_t axis = side / 2, one = std::size_t{1} << axis, second = std::size_t{1} << (axis + 1) % 3, third = std::size_t{1} << (axis + 2) % 3, first = side % 2 == 0 ? 0 : one;
        const std::array<Vec3, 4> round{corner(first), corner(first | second), corner(first | second | third), corner(first | third)};
        std::array<Vec3, 4> ends;
        std::size_t many = 0;
        for (std::size_t k = 0; k < 4; ++k) {
            const Vec3 a = round[k], b = round[(k + 1) % 4];
            const float before = dot(a, cut.normal) - cut.far, behind = dot(b, cut.normal) - cut.far;
            if ((before > 0) != (behind > 0)) {
                ends[many++] = a + (b - a) * (before / (before - behind));
            }
        }
        const Place low = box.low + Vec3{static_cast<float>(cube.x), static_cast<float>(cube.y), static_cast<float>(cube.z)} * box.apart;
        for (std::size_t k = 0; k + 1 < many; k += 2) {
            lines.line(low + ends[k] * box.apart, low + ends[k + 1] * box.apart, kWall);
        }
    }
}

void draw_walls(DebugLines& lines, const ProbeBox& box, const ProbeWalls& walls) {
    const std::int32_t x = box.counts.x - 1, z = box.counts.z - 1;
    for (std::size_t i = 0; i < walls.cubes().size(); ++i) {
        const auto number = static_cast<std::int32_t>(i);
        std::array<std::int32_t, ProbeWalls::kMostInACube + 1> waiting{walls.cubes()[i]};
        for (std::size_t waits = 1; waits > 0;) {
            if (const std::int32_t at = waiting[--waits]; at >= 0) {
                const ProbeWalls::Cut& cut = walls.cuts()[static_cast<std::size_t>(at)];
                draw_plane(lines, box, {number % x, number / (x * z), number / x % z}, cut);
                waiting[waits++] = cut.before, waiting[waits++] = cut.behind;
            }
        }
    }
}

}  // namespace

void draw_probes(DebugLines& lines, const LightProbes& light, const ProbeLinesRules& rules) {
    draw_grid(lines, light.box, light.probes, rules, kFine);
    if (!light.wide_probes.empty()) {
        draw_grid(lines, light.wide, light.wide_probes, rules, kCoarse);
    }
    if (rules.walls && light.walls != nullptr && !light.probes.empty()) {
        draw_walls(lines, light.box, *light.walls);
    }
}

}  // namespace engine
