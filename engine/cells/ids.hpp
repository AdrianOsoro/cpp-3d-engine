// What a CellStore keeps, by number. Apart from cell_store.hpp, for who only draws or only lists.
#pragma once

#include <cstdint>

namespace engine {

// A mesh of cells (voxel/mesh.hpp) that a CellStore keeps. As with MeshId, one that was forgotten never means anything again, and {} is none.
enum class CellMeshId : std::uint32_t {};

}  // namespace engine
