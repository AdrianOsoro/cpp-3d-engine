#include "engine/cells/owned_cell_mesh.hpp"

#include <utility>

#include "engine/cells/cell_store.hpp"

namespace engine {

OwnedCellMesh::OwnedCellMesh(CellStore& store, const Mesh& mesh) : store_(&store), id_(store.keep(mesh)) {}

OwnedCellMesh::~OwnedCellMesh() {
    if (id_ != CellMeshId{}) {
        store_->forget(id_);
    }
}

OwnedCellMesh::OwnedCellMesh(OwnedCellMesh&& other) noexcept : store_(std::exchange(other.store_, nullptr)), id_(std::exchange(other.id_, {})) {}

OwnedCellMesh& OwnedCellMesh::operator=(OwnedCellMesh&& other) noexcept {
    OwnedCellMesh before(std::move(other));  // and what this had goes with it
    std::swap(store_, before.store_);
    std::swap(id_, before.id_);
    return *this;
}

}  // namespace engine
