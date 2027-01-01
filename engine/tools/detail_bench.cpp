// What simpler levels of a model are worth: how many triangles each has, how far it is off and how long it took to make; how many corners a card works out for each triangle, as
// they come and put in order; and how many clusters that makes.
//   engine_detail_bench [--shine HOW_MUCH] [--save FOLDER] MODEL.glb ...    --shine: as in SimplerRules. --save: also writes every level as FOLDER/NAME-LEVEL.shape, for engine_view_model, without what the model says of
//   its single things: that counts corners and triangles that are no longer there
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/base/timing.hpp"
#include "engine/render/cache_order.hpp"
#include "engine/render/clusters.hpp"
#include "engine/render/packed_shape.hpp"
#include "engine/render/simpler.hpp"
#include "engine/tools/convert/gltf.hpp"

using namespace engine;

namespace {

struct Sums {
    double triangles = 0, misses = 0, misses_ordered = 0;
    std::size_t clusters = 0;
    double order_ms = 0, clusters_ms = 0, pack_ms = 0;
    void add(const Shape& shape) {
        const std::size_t whole = shape.triangles.size() / 3;
        const auto count = static_cast<double>(whole);
        triangles += count, misses += misses_for_each(shape.triangles) * count;
        Stopwatch watch;
        const Shape ordered = in_cache_order(shape).shape;
        order_ms += watch.milliseconds(), misses_ordered += misses_for_each(ordered.triangles) * count;
        watch = {};
        clusters += clusters_of(ordered).clusters.size(), clusters_ms += watch.milliseconds();
        watch = {};
        const PackedShape small = packed(ordered);
        pack_ms += small.corners.size() == ordered.corners.size() ? watch.milliseconds() : 0;
    }
    void print(std::size_t level, float error) const {
        std::println("  {:5}  {:9.0f}  {:8.2f}  {:6.3f}  {:7.3f}  {:8}  {:8.0f}  {:11.0f}  {:7.0f}", level, triangles, static_cast<double>(error) * 1000, misses / triangles, misses_ordered / triangles, clusters,
                     order_ms, clusters_ms, pack_ms);
    }
};

// What `before` says of the corners that are left, each with its new number.
std::vector<ShapePart::Before> still_there(const std::vector<ShapePart::Before>& before, const std::vector<std::uint32_t>& from) {
    std::vector<ShapePart::Before> out;
    for (std::size_t i = 0; i < from.size(); ++i) {
        if (const auto one = std::ranges::lower_bound(before, from[i], {}, &ShapePart::Before::corner); one != before.end() && one->corner == from[i]) {
            out.push_back({.corner = static_cast<std::uint32_t>(i), .along = one->along});
        }
    }
    return out;
}

void measure(const std::filesystem::path& file, const std::filesystem::path& folder, float shine, Jobs& jobs) {
    ShapeModel model = convert::read_gltf(file).model;
    std::vector<const Shape*> shapes;
    shapes.reserve(model.parts.size());
    Sums original;
    for (const ShapePart& part : model.parts) {
        shapes.push_back(&part.shape);
        original.add(part.shape);
    }
    const Stopwatch watch;
    std::vector<SimplerThing> levels = simpler_levels(shapes, {.shine = shine}, &jobs);
    const double levels_ms = watch.milliseconds();
    std::println("{}: {} parts, all levels in {:.0f} ms", file.stem().string(), shapes.size(), levels_ms);
    std::println("  level  triangles  error mm  misses  ordered  clusters  order ms  clusters ms  pack ms");
    original.print(0, 0);
    if (!folder.empty() && !model.nodes.empty()) {
        std::println("  the saved levels come without its {} nodes and {} meshes", model.nodes.size(), model.meshes.size());
    }
    model.nodes.clear(), model.meshes.clear();
    for (std::size_t i = 0; i < levels.size(); ++i) {
        Sums sums;
        std::ranges::for_each(levels[i].shapes, [&](const SimplerShape& one) { sums.add(one.shape); });
        sums.print(i + 1, levels[i].error);
        if (!folder.empty()) {
            ShapeModel level = model;
            for (std::size_t part = 0; part < shapes.size(); ++part) {
                level.parts[part].before = still_there(model.parts[part].before, levels[i].shapes[part].from);
                level.parts[part].shape = std::move(levels[i].shapes[part].shape);
            }
            std::erase_if(level.parts, [](const ShapePart& part) { return part.shape.triangles.empty(); });
            save_shape_model(folder / std::format("{}-{}.shape", file.stem().string(), i + 1), level);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::filesystem::path folder;
    std::string shine = "0";
    std::vector<std::filesystem::path> files;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--save" && i + 1 < argc) {
            folder = argv[++i];
        } else if (std::string_view(argv[i]) == "--shine" && i + 1 < argc) {
            shine = argv[++i];
        } else {
            files.emplace_back(argv[i]);
        }
    }
    if (files.empty()) {
        std::println(stderr, "engine_detail_bench [--shine HOW_MUCH] [--save FOLDER] MODEL.glb ...");
        return 2;
    }
    try {
        if (!folder.empty()) {
            std::filesystem::create_directories(folder);
        }
        Jobs jobs;
        for (const std::filesystem::path& file : files) {
            measure(file, folder, std::stof(shine), jobs);
        }
    } catch (const std::exception& error) {
        std::println(stderr, "engine_detail_bench: {}", error.what());
        return 1;
    }
    return 0;
}
