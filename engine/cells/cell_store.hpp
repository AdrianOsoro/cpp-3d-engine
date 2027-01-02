// Whoever keeps what is large and seldom changes of worlds made of cells, for those who draw them: what Renderer is for shapes. What a picture shows of it is
// named in CellsShown.
//
// It has no call with an empty body, and may get none (tests/pure_calls.cmake): who cannot do one of these has to say so, and not do nothing in silence.
#pragma once

#include <cstddef>
#include <span>

#include "engine/cells/ids.hpp"

namespace engine {

struct LitCellsNews;
struct Material;
struct Mesh;
struct PatternLevels;
struct Patterns;

// How much a store holds on the card. What limits it is not decided here: who loads the world reads this and asks for less (view/world_loader_memory.cpp).
struct CellMemory {
    std::size_t meshes = 0;    // bytes of those that are kept
    std::size_t reserved = 0;  // bytes taken from the card for them, free places and what is on its way included: never less than `meshes`
    friend bool operator==(const CellMemory&, const CellMemory&) = default;
};

class CellStore {
public:
    virtual ~CellStore() = default;

    // The mesh is copied at once and is there for the next picture. Throws NoRoom (base/no_room.hpp) if there is no memory left for it; then all that was kept
    // before is still good. OwnedCellMesh forgets by itself.
    virtual CellMeshId keep(const Mesh& mesh) = 0;
    // What is not there, or no longer, is a mistake that the log tells. Its room is used again, so no snapshot that is still to be drawn may name it.
    virtual void forget(CellMeshId mesh) noexcept = 0;
    virtual CellMemory memory() const = 0;

    virtual void use_materials(std::span<const Material> materials) = 0;  // what the numbers in a mesh mean, from now on
    virtual void use_patterns(const Patterns& patterns) = 0;              // what Material::pattern means; see Painter::use_patterns()
    virtual void use_patterns(const PatternLevels& ready) = 0;            // the same for whoever has made the smaller ones beside the frames
    virtual void light(const LitCellsNews& news) = 0;                     // the light that spreads from cell to cell, see Painter::light_cells()

    // Land that lies wholly within so many metres of every eye may be coarser in CellCasters::coarser. Of all views the least, 0 if one allows none.
    virtual double coarse_within() const = 0;
};

}  // namespace engine
