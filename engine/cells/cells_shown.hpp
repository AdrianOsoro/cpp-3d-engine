// What a picture shows of worlds made of cells: the part of a Snapshot that a CellStore's renderer draws.
//
//   CellsShown& cells = snapshot.part<CellsShown>();
//   cells.pieces.push_back({.mesh = mesh, .corner = {512, 64, -96}});
//   cells.casters = land_casters;     // a pointer: the long lists are not copied for each picture
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/cells/ids.hpp"
#include "engine/render/ids.hpp"

namespace engine {

// A piece of land, or a figure of small cells.
struct CellPiece {
    CellMeshId mesh{};
    Place corner;             // of the section, in metres of the world
    float cell = 1;           // width of a cell in metres: 1, 2, 4, 8 or 16
    std::uint8_t skirts = 0;  // a bit for each Side whose skirt is wanted
    InstanceId id{};          // whose picture this is, for what moves; nothing else has the same one with the same mesh. {}: the land, which stands still
    friend bool operator==(const CellPiece&, const CellPiece&) = default;
};

// All that stands still and may throw a shadow into a picture, seen or not. Made once and never written to again: as long as it is the same one, the shadows
// of the land are still good, and whoever draws need not compare the lists.
struct CellCasters {
    std::vector<CellPiece> fine;  // in the detail in which they are drawn
    // The same land, for shadows that are only seen from far away, and it saves the card most of the work: what lies wholly within `within` metres of an eye
    // may be coarser here. With several eyes only what lies so near to each of them, for all views draw with the same lists. Empty: `fine` serves for that too.
    std::vector<CellPiece> coarser;
    double within = 0;  // CellStore::coarse_within() when these were chosen
};

// A SnapshotPart. In any order; nearest first lets the card skip what is hidden.
struct CellsShown {
    std::vector<CellPiece> pieces;
    std::vector<CellPiece> moving_casters;        // people, loose boxes: whatever is in another place in each picture, seen or not
    std::shared_ptr<const CellCasters> casters;  // none: the land throws no shadow

    void clear();        // keeps the memory of its own lists
    bool empty() const;  // casters alone are something too: they may stand behind the eye
};

}  // namespace engine
