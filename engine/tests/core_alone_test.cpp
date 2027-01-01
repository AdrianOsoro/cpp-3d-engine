// A game without cells: it links engine_core, engine_rigid, engine_render and engine_scene and nothing else. All are linked whole, so whatever one of them needs from elsewhere
// the linker misses, and whatever it brings along tests/no_cells.cmake sees.
#include <cmath>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/render/order.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/things.hpp"
#ifdef WITH_CELLS  // the same program once more with a stranger, or nobody would know that the check sees one
#include "engine/voxel/looks.hpp"
#endif

#ifndef ENGINE_PROFILER
#error "engine_core does not say whether there is a profiler"
#endif

using namespace engine;

int main() {
    Jobs jobs(2);
    rigid::World world({});
    world.add({.solid = {.half = {10, 0.5F, 10}}, .where = {{0, -0.5, 0}, {}}, .density = 0});
    const rigid::BodyId crate = world.add({.solid = {.half = {0.5F, 0.5F, 0.5F}}, .where = {{0, 3, 0}, {}}, .density = 500});
    Things things;
    const Thing thing = things.make(Pose{});
    for (int i = 0; i < 180; ++i) {
        world.step(1.0F / 60, &jobs);
        things.get<Pose>(thing)->at = world.where(crate).at;
    }
    CHECK(std::abs(things.get<Pose>(thing)->at.y - 0.5) < 0.02);
    SurfaceMaterials materials;
    Snapshot snapshot;
    snapshot.add({.at = things.get<Pose>(thing)->at, .mesh = MeshId{1}, .material = materials.add({}), .id = InstanceId{1}});
    DrawOrder drawn;
    order(snapshot, materials, drawn);
    CHECK(drawn.runs.size() == 1 && drawn.runs[0].needs.moves);
#ifdef WITH_CELLS
    CHECK(far_looks(std::vector<Look>(1)).size() == 1);
#endif
}
