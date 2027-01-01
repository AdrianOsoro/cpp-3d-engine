// What a picture shows of worlds made of cells: pieces of land, and figures of small cells. The meshes themselves are in voxel/mesh.hpp.
#pragma once

#include <cstdint>

#include "engine/base/maths.hpp"

namespace engine {

enum class MeshHandle : std::uint32_t {};  // a mesh that the painter keeps in its own memory; never MeshHandle{}

struct DrawItem {
    MeshHandle mesh{};
    Place corner;             // of the section, in metres
    float cell = 1;           // width of a cell in metres: 1, 2, 4, 8 or 16
    std::uint8_t skirts = 0;  // a bit for each Side whose skirt is wanted
    // Whose picture this is, for what moves: any number but 0 that stays the same from picture to picture and that nothing else has with
    // the same mesh, such as number_of(Thing). 0 is the land, which stands still. A painter that smooths edges over time asks for it: it
    // remembers where the thing was when it was last drawn.
    std::uint64_t thing = 0;
};

// The free value of a Side. In a word that says how a surface looks it means: this belongs to a model, and faces anywhere.
inline constexpr std::uint32_t kModelSide = 7;

struct BoxEdges {  // of a cell, or of a shape within one
    Place low, high;
};

}  // namespace engine
