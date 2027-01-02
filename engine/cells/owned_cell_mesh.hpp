// A mesh in a CellStore that is forgotten when this goes. So nothing is left behind on a way out that nobody thought of.
#pragma once

#include "engine/cells/ids.hpp"

namespace engine {

class CellStore;
struct Mesh;

class OwnedCellMesh {
public:
    OwnedCellMesh() = default;                       // none
    OwnedCellMesh(CellStore& store, const Mesh& mesh);  // keeps it, and throws what CellStore::keep() throws. The store has to outlive this
    ~OwnedCellMesh();
    OwnedCellMesh(OwnedCellMesh&& other) noexcept;
    OwnedCellMesh& operator=(OwnedCellMesh&& other) noexcept;  // what it had before is forgotten

    CellMeshId id() const { return id_; }  // {} if there is none

private:
    CellStore* store_ = nullptr;
    CellMeshId id_{};
};

}  // namespace engine
