// What a painter is told comes into the slow picture as what a snapshot says: shapes, boxes of models and cells of land give the same light.
#include <array>
#include <cmath>
#include <print>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/still/cells/still_painter.hpp"
#include "engine/still/colours.hpp"
#include "engine/still/still_renderer.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/lit_cells.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;
using namespace engine::still;

namespace {

constexpr int kEdge = 24;
constexpr Rules kRules{.paths = kWatched ? 64 : 256};
const Camera kCamera = Camera::looking({1.5, 2, 3}, {0.5, 0.5, 0.5}, 40, kEdge, kEdge);

Vec3 mean_of(const Light& light) {
    Vec3 sum{};
    for (const Vec3 one : light.pixels) {
        sum = sum + one;
    }
    return sum * (1.0F / static_cast<float>(light.pixels.size()));
}

Vertex corner(int x, int y, int z, Side side, std::uint16_t material) {
    return {.place = static_cast<std::uint32_t>(x) * 16 | static_cast<std::uint32_t>(y) * 16 << 10 | static_cast<std::uint32_t>(z) * 16 << 20, .look = material | static_cast<std::uint32_t>(index_of(side)) << 16};
}
// One cell, from 0 to 1 each way, as a Mesher would make it.
Mesh one_cell(std::uint16_t material) {
    constexpr std::array<std::array<std::array<int, 3>, 4>, 6> kFaces{{{{{1, 0, 0}, {1, 1, 0}, {1, 1, 1}, {1, 0, 1}}}, {{{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}}}, {{{0, 1, 0}, {0, 1, 1}, {1, 1, 1}, {1, 1, 0}}}, {{{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}}, {{{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}}, {{{0, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 0}}}}};
    Mesh mesh;
    for (const Side side : kSides) {
        for (const auto& [x, y, z] : kFaces[index_of(side)]) {
            mesh.vertices.push_back(corner(x, y, z, side, material));
        }
    }
    mesh.starts.fill(24), mesh.starts[0] = 0;
    return mesh;
}
BoxModel one_box(const Material& material) {
    BoxModel model{.name = "box", .drives = {}, .parts = {{.name = "all", .on = -1, .pivot = {}, .motions = {}}}, .boxes = {{.low = {0, 0, 0}, .high = {1, 1, 1}}}, .palette = {material}};
    model.colours = 1;
    return model;
}

}  // namespace

int main() {
    Jobs jobs;
    const Material red{.red = 0.7F, .green = 0.2F, .blue = 0.1F, .rough = 0.5F};
    const std::array<std::uint16_t, 1> first{0};

    StillPainter painter;
    painter.use_materials({&red, 1});
    const DrawItem cell{.mesh = painter.keep(one_cell(0)), .corner = {}};
    const Still land = painter.still(kCamera, {&cell, 1}, {&cell, 1}, kEdge, kEdge, kRules, jobs);
    CHECK(land.triangles == 12);  // in both lists, but there once

    const ModelHandle box = painter.keep_model(one_box(red));
    const std::array places{placement(Transform{}, kCamera.eye)};
    const std::array models{ModelGroup{.model = box, .placements = places, .variants = first}};
    painter.place_models(models);
    const Still model = painter.still(kCamera, {}, {}, kEdge, kEdge, kRules, jobs);
    painter.place_models({});

    // The box of the painter once more, as a shape; and the same by way of a snapshot.
    Shape shape;
    const Mesh mesh = one_cell(0);
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const Vertex& one = mesh.vertices[i];
        const float out = is_positive(one.side()) ? 1.0F : -1.0F;
        const int axis = axis_of(one.side());
        shape.corners.push_back({.at = Vec3{static_cast<float>(one.x()), static_cast<float>(one.y()), static_cast<float>(one.z())} * (1.0F / 16), .normal = {axis == 0 ? out : 0, axis == 1 ? out : 0, axis == 2 ? out : 0}});
    }
    for (std::uint32_t i = 0; i < 24; i += 4) {
        for (const std::uint32_t k : {0U, 1U, 2U, 0U, 2U, 3U}) {
            shape.triangles.push_back(i + k);
        }
    }
    CHECK(is_closed(shape.corners, shape.triangles));
    const Surface surface{.red = red.red, .green = red.green, .blue = red.blue, .rough = red.rough};
    const std::array things{ShapeThing{.at = places[0], .surface = surface}};
    const std::array shapes{ShapeGroup{.shape = painter.keep_shape(shape), .things = things}};
    painter.place_shapes(shapes);
    const Still by_painter = painter.still(kCamera, {}, {}, kEdge, kEdge, kRules, jobs);
    painter.place_shapes({});

    StillRenderer renderer(jobs, kRules);
    Snapshot snapshot;
    snapshot.add({.at = {}, .mesh = renderer.keep(shape), .material = renderer.keep(SurfaceMaterial{.surface = surface})});
    const View view{.camera = kCamera, .width = kEdge, .height = kEdge};
    renderer.draw(snapshot, {&view, 1});
    CHECK(renderer.picture(view.id).light.pixels == by_painter.light.pixels);
    CHECK(land.light.pixels == by_painter.light.pixels);
    const Vec3 should = mean_of(by_painter.light), got = mean_of(model.light);
    std::println("a cell and a shape: the same floats. A box of a model: {:.5f} {:.5f} {:.5f}, should be {:.5f} {:.5f} {:.5f}", got.x, got.y, got.z, should.x, should.y, should.z);
    CHECK(length(got - should) < 0.003F * length(should));

    // A cell that glows gives others the light that light_cells() says, and looks as bright as the day says.
    const Material lamp{.red = 1, .green = 1, .blue = 1, .glows = true};
    painter.use_materials({&lamp, 1});
    Daylight night = afternoon();
    night.sun_light = {}, night.sky_light = {}, night.sky.assign(night.sky.size(), {}), night.haze_metres = INFINITY, night.glowing = 3;
    painter.use_daylight(night);
    painter.light_cells({.low = {}, .sections = {1, 1, 1}, .glow = {0.5F, 0.5F, 0.5F}, .changed = {}});
    const Camera close = Camera::looking({0.5, 0.5, 3}, {0.5, 0.5, 0.5}, 10, kEdge, kEdge);
    const float seen = mean_of(painter.still(close, {&cell, 1}, {}, kEdge, kEdge, kRules, jobs).light).x;
    std::println("a cell that glows looks {:.3f} bright (3)", seen);
    CHECK(std::abs(seen - 3) < 1e-3F);
}
