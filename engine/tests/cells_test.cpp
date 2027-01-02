// Land of cells in a snapshot, and the store of its meshes: what fills them may be gone before the picture is made, a store that is full takes nothing away, and
// no mesh is left behind on any way out.
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/base/must.hpp"
#include "engine/base/no_room.hpp"
#include "engine/cells/cell_store.hpp"
#include "engine/cells/cells_shown.hpp"
#include "engine/cells/owned_cell_mesh.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/measure/heap_refuse.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/plain_renderer.hpp"
#include "engine/view/lit_cells.hpp"
#include "engine/view/material.hpp"
#include "engine/view/relief.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;

namespace {

static_assert(std::is_abstract_v<CellStore> && !std::is_copy_constructible_v<OwnedCellMesh> && !std::is_copy_assignable_v<OwnedCellMesh> && std::is_nothrow_move_constructible_v<OwnedCellMesh> &&
              std::is_nothrow_move_assignable_v<OwnedCellMesh>);

Mesh mesh_of(std::size_t corners) {
    Mesh mesh;
    mesh.vertices.resize(corners);
    return mesh;
}

class SmallStore final : public CellStore {
public:
    explicit SmallStore(std::size_t room) : room_(room) {}
    CellMeshId keep(const Mesh& mesh) override {
        const std::size_t bytes = mesh.vertices.size() * sizeof(Vertex);
        if (used_ + bytes > room_) {
            throw NoRoom("the store is full");
        }
        const CellMeshId id = meshes_.add(mesh);
        used_ += bytes;
        ++kept;
        return id;
    }
    void forget(CellMeshId id) noexcept override {
        const Mesh* const mesh = meshes_.find(id);
        if (!ENGINE_SHOULD(mesh != nullptr)) {
            ++mistakes;
            return;
        }
        used_ -= mesh->vertices.size() * sizeof(Vertex);
        --kept;
        meshes_.remove(id);
    }
    CellMemory memory() const override { return {.meshes = used_, .reserved = room_}; }
    void use_materials(std::span<const Material> materials) override { told += materials.size(); }
    void use_patterns(const Patterns& patterns) override { told += patterns.images.size(); }
    void use_patterns(const PatternLevels& ready) override { told += ready.images.size(); }
    void light(const LitCellsNews& news) override { told += news.changed.size(); }
    double coarse_within() const override { return 300; }
    const Mesh* find(CellMeshId id) const { return meshes_.find(id); }

    std::size_t kept = 0, mistakes = 0, told = 0;

private:
    std::size_t room_, used_ = 0;
    Handles<CellMeshId, Mesh> meshes_;
};

std::size_t corners_of(const SmallStore& store, std::span<const CellPiece> pieces) {  // what a picture would show
    std::size_t corners = 0;
    for (const CellPiece& piece : pieces) {
        corners += store.find(piece.mesh)->vertices.size();
    }
    return corners;
}

void test_inputs_gone() {
    SmallStore store(1 << 20);
    PlainRenderer renderer;
    renderer.takes = {kind_of<CellsShown>()};
    Snapshot snapshot;
    const OwnedCellMesh land(store, mesh_of(8)), figure(store, mesh_of(4));
    {
        auto casters = std::make_shared<CellCasters>();
        casters->fine = {{.mesh = land.id(), .corner = {32, 0, 0}}, {.mesh = land.id(), .corner = {64, 0, 0}}};
        casters->within = store.coarse_within();
        auto pieces = std::make_unique<std::vector<CellPiece>>(3, CellPiece{.mesh = land.id(), .corner = {1e6, 2, 3}, .cell = 4, .skirts = 5});
        CellsShown& cells = snapshot.part<CellsShown>();
        cells.pieces.assign(pieces->begin(), pieces->end());
        cells.moving_casters.push_back({.mesh = figure.id(), .corner = {1, 2, 3}, .cell = 0.0625F, .id = InstanceId{9}});
        cells.casters = std::move(casters);
        *pieces = {};
    }
    const std::array<View, 2> views{View{.id = ViewId{1}}, View{.id = ViewId{2}}};
    renderer.draw(snapshot, views);
    const CellsShown* const shown = snapshot.find_part<CellsShown>();
    CHECK(shown != nullptr && corners_of(store, shown->pieces) == 24 && corners_of(store, shown->moving_casters) == 4 && corners_of(store, shown->casters->fine) == 16);
    CHECK((shown->pieces[2] == CellPiece{.mesh = land.id(), .corner = {1e6, 2, 3}, .cell = 4, .skirts = 5}) && shown->moving_casters[0].id == InstanceId{9} && shown->casters->within == 300);
    renderer.takes.clear();
    CHECK(throws<std::invalid_argument>([&] { renderer.draw(snapshot, views); }));

    const std::weak_ptr<const CellCasters> held = shown->casters;
    snapshot.clear();
    CHECK(held.expired() && snapshot.find_part<CellsShown>() == nullptr);
    renderer.draw(snapshot, views);
    snapshot.part<CellsShown>().casters = std::make_shared<const CellCasters>();  // behind the eye, say
    CHECK(snapshot.find_part<CellsShown>() != nullptr);
}

void test_still_picture() {
    Snapshot snapshot;
    const auto casters = std::make_shared<const CellCasters>();
    const auto picture = [&] {
        snapshot.clear();
        CellsShown& cells = snapshot.part<CellsShown>();
        for (std::uint32_t i = 0; i < 3000; ++i) {
            cells.pieces.push_back({.mesh = CellMeshId{i + 1}, .corner = {32.0 * i, 0, 0}});
        }
        cells.moving_casters.push_back({.mesh = CellMeshId{1}, .corner = {}});
        cells.casters = casters;
    };
    picture();
    heap::Meter meter;
    for (int i = 0; i < 5; ++i) {
        picture();
    }
    CHECK(meter.next_frame().asked == 0);
}

void test_owned() {
    SmallStore store(1 << 20);
    {
        OwnedCellMesh a(store, mesh_of(4)), b(store, mesh_of(8)), none;
        const CellMeshId first = a.id(), second = b.id();
        CHECK(store.kept == 2 && none.id() == CellMeshId{} && first != second);
        OwnedCellMesh c = std::move(a);
        CHECK(c.id() == first && store.kept == 2);
        c = std::move(b);  // the first is forgotten
        CHECK(c.id() == second && store.kept == 1 && store.find(first) == nullptr);
        OwnedCellMesh& same = c;
        c = std::move(same);
        CHECK(c.id() == second && store.kept == 1);
        c = {};
        CHECK(store.kept == 0 && c.id() == CellMeshId{});
        c = OwnedCellMesh(store, mesh_of(4));
        CHECK(store.kept == 1);
    }
    CHECK(store.kept == 0 && store.mistakes == 0 && store.memory().meshes == 0);
}

void test_full_store() {
    SmallStore store(100 * sizeof(Vertex));
    std::vector<OwnedCellMesh> land;
    land.reserve(4);
    land.emplace_back(store, mesh_of(60));
    CHECK(throws<NoRoom>([&] { land.emplace_back(store, mesh_of(60)); }));
    CHECK(land.size() == 1 && store.find(land[0].id())->vertices.size() == 60 && store.memory().meshes == 60 * sizeof(Vertex));
    CHECK(throws<NoRoom>([&] { land[0] = OwnedCellMesh(store, mesh_of(41)); }) && store.find(land[0].id()) != nullptr);  // and what was there stays
    land.emplace_back(store, mesh_of(40));
    land.erase(land.begin());
    land.emplace_back(store, mesh_of(60));  // there is room again
    CHECK(store.kept == 2 && store.mistakes == 0);
}

// The heap refuses once, at each place where it is asked, while a column of land is made of several meshes.
void test_ways_out() {
    SmallStore store(1 << 20);
    std::vector<OwnedCellMesh> land;
    land.emplace_back(store, mesh_of(4));
    const Mesh mesh = mesh_of(16);
    int refused = 0;
    for (long after = 0;; ++after) {
        heap::refuse_after = after;
        const bool failed = throws<std::bad_alloc>([&] {
            std::vector<OwnedCellMesh> column;
            for (int i = 0; i < 5; ++i) {
                column.push_back(OwnedCellMesh(store, mesh));
            }
            land = std::move(column);
        });
        heap::refuse_after = -1;
        CHECK(store.kept == land.size() && store.mistakes == 0);
        if (!failed) {
            break;
        }
        CHECK(land.size() == 1);
        ++refused;
    }
    CHECK(refused > 5 && land.size() == 5);
    land.clear();
    CHECK(store.kept == 0 && store.memory().meshes == 0);
}

void test_told() {
    SmallStore store(0);
    CellStore& any = store;
    any.use_materials(std::array<Material, 3>{});
    any.use_patterns(Patterns{.images = std::vector<Image>(2), .reliefs = {}});
    any.use_patterns(PatternLevels{.images = std::vector<std::vector<Image>>(4), .reliefs = {}});
    any.light(LitCellsNews{.changed = std::array<LitSection, 1>{}});
    CHECK(store.told == 10);
}

}  // namespace

int main() {
    test_inputs_gone();
    test_still_picture();
    test_owned();
    test_full_store();
    test_ways_out();
    test_told();
}
