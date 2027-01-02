// The same shape with fewer triangles, for when it is far away: lists of triangles for the corners that it has already. So whatever moves its corners, such as bones, moves all levels.
// render/levels_of_detail.hpp makes them, and card/shapes.hpp chooses one for each thing and for each that looks at it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine {

struct ShapeLevel {
    std::uint32_t first = 0, count = 0;  // in ShapeLevels::triangles; none is left of a small part of a large thing
    float error = 0;                     // metres, as in SimplerShape: for shadows
    float seen = 0;                      // and for the eye
    friend bool operator==(const ShapeLevel&, const ShapeLevel&) = default;
};
struct ShapeLevels {
    std::vector<std::uint32_t> triangles{};  // three corners each, of all levels one after another
    std::vector<ShapeLevel> levels{};        // each coarser than the one before; the shape itself, which is level 0, is not among them
    // A box round the whole thing as it was modelled: how near it is decides. All parts of it have the same one and the same errors, so they change level together: otherwise a gap would open between two
    // that touch.
    Vec3 middle{}, half{};
    bool empty() const { return levels.empty(); }
    friend bool operator==(const ShapeLevels&, const ShapeLevels&) = default;
};
// Throws std::invalid_argument if they are not of a shape with so many corners.
void must_fit(const ShapeLevels& levels, std::size_t corners);

inline constexpr std::size_t kMostLevels = 31;
inline constexpr float kLevelMargin = 0.2F;
// Which level will do where it may be off by `allowed` metres; 0: the shape itself. `before`: the one of the picture before. A coarser one is taken only once it is better than it need be by the margin,
// and kept for as long as it will do: so a thing that stands where two levels meet does not go to and fro.
std::uint32_t level_for(std::span<const ShapeLevel> levels, float allowed, std::uint32_t before = 0);
// The same by ShapeLevel::error, and without a picture before: the same place has the same level every time.
std::uint32_t level_for_shadow(std::span<const ShapeLevel> levels, float allowed);

}  // namespace engine
