#include "engine/view/cells_in_light.hpp"

#include <array>
#include <map>
#include <numbers>

namespace engine {

void add_cells(BouncedLight& light, const Mesh& mesh, Place corner, float cell, std::span<const Material> materials, const std::optional<Vec3>& glow) {
    constexpr float kOfCell = 1.0F / 16;  // in what the corners of a Mesh are counted
    std::map<std::uint16_t, Shape> shapes;  // in the order of their numbers, so that it is the same every time
    for (const Layer layer : {Layer::solid, Layer::cut_out}) {
        const std::span<const Vertex> corners = mesh.layer(layer);
        for (std::size_t i = 0; i + 3 < corners.size(); i += 4) {
            Shape& shape = shapes[corners[i].material()];
            const auto first = static_cast<std::uint32_t>(shape.corners.size());
            for (std::size_t k = 0; k < 4; ++k) {
                const Vertex& one = corners[i + k];
                shape.corners.push_back({.at = Vec3{static_cast<float>(one.x()), static_cast<float>(one.y()), static_cast<float>(one.z())} * (kOfCell * cell)});
            }
            for (const std::uint32_t k : {0U, 1U, 2U, 0U, 2U, 3U}) {
                shape.triangles.push_back(first + k);
            }
        }
    }
    const Transform at{corner, {}};
    for (const auto& [number, shape] : shapes) {
        const Material& material = materials[number];
        if (!material.glows) {
            light.add(shape, at, {material.red, material.green, material.blue});
        } else if (glow) {
            light.add_lit(shape, at, *glow);
        }
    }
}

Lamp lamp_of_cell(Int3 cell, Vec3 glow, int free_sides) {
    // A dull face that shines with L sends out pi L for each square metre. The same from a point, in all directions alike, is L / 4 pi in the measure of Lamp::light.
    constexpr float kOfFace = 1 / (4 * std::numbers::pi_v<float>);
    constexpr float kToCorner = 0.87F;  // from the middle of the cube: the lamp itself ends there
    return {.at = {cell.x + 0.5, cell.y + 0.5, cell.z + 0.5}, .light = glow * (static_cast<float>(free_sides) * kOfFace), .reach = 24, .shadows = true, .body = kToCorner};
}

}  // namespace engine
