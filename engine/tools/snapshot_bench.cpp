// How long it takes to fill a snapshot, to put it in order and to count it from the eye: engine_snapshot_bench [COUNT]
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <print>
#include <vector>

#include "engine/render/from_eye.hpp"
#include "engine/render/order.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tools/arguments.hpp"

using namespace engine;

namespace {

constexpr int kRounds = 200;
constexpr std::uint32_t kMeshes = 300, kMaterials = 80;

enum class Who { all_have_ids, half_stand_still, ids_of_64_bits };

void measure(const char* name, std::uint32_t count, Who who) {
    Dice dice;
    SurfaceMaterials materials;
    Handles<MeshId, int> meshes;
    std::vector<MaterialId> material;
    std::vector<MeshId> mesh;
    material.reserve(kMaterials), mesh.reserve(kMeshes);
    for (std::uint32_t i = 0; i < kMaterials; ++i) {
        material.push_back(materials.add({.surface = {.clear = i % 20 == 0 ? 0.9F : 0.0F, .holes = i % 20 == 1 ? 0.5F : 0.0F}}));
    }
    for (std::uint32_t i = 0; i < kMeshes; ++i) {
        mesh.push_back(meshes.add(0));
    }
    std::vector<Instance> things(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const bool still = who == Who::half_stand_still && i % 2 == 0;
        const auto metres = [&] { return dice.next(2'000'000) * 0.001; };
        const std::uint64_t id = who == Who::ids_of_64_bits ? std::uint64_t{dice.next(~0U)} << 32 | dice.next(~0U) : i + 1;
        things[i] = {.at = {metres(), metres(), metres()}, .mesh = mesh[dice.next(kMeshes)], .material = material[dice.next(kMaterials)], .id = InstanceId{still ? 0 : id}, .stays = still ? 1U : 0U};
    }
    Snapshot snapshot;
    DrawOrder drawn;
    const double fill = tools::best_ms(kRounds, [&] {
        snapshot.clear();
        for (const Instance& one : things) {
            snapshot.add(one);
        }
    });
    std::vector<double> times;
    times.reserve(kRounds);
    for (int i = 0; i < kRounds; ++i) {
        times.push_back(tools::best_ms(1, [&] { order(snapshot, materials, drawn); }));
    }
    std::ranges::sort(times);
    std::vector<Placement> placed(count);
    const double count_from_eye = tools::best_ms(kRounds, [&] { from_eye(snapshot, drawn.instances, {1000, 2, 1000}, placed); });

    // The same keys with std::sort, without the work of making them.
    std::vector<DrawOrder::Record> records(count);
    const double usual = tools::best_ms(kRounds, [&] {
        for (std::uint32_t i = 0; i < count; ++i) {
            records[i] = {drawn.work.words.front()[i], i};
        }
        std::ranges::sort(records, [](const auto& a, const auto& b) { return a.key < b.key; });
    });
    std::println("{:>7} {:<17} fill {:5.0f} us, order {:5.0f} us (middle {:5.0f}), {} runs, {} word(s); std::sort alone {:5.0f} us; from the eye {:4.0f} us", count, name, fill * 1000, times.front() * 1000,
                 times[times.size() / 2] * 1000, drawn.runs.size(), drawn.work.words.size(), usual * 1000, count_from_eye * 1000);
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::uint32_t> counts{10'000, 100'000};
    if (argc > 1) {
        counts = {static_cast<std::uint32_t>(std::max(1.0, tools::numbers(argv[1]).at(0)))};
    }
    for (const std::uint32_t count : counts) {
        measure("all have ids", count, Who::all_have_ids);
        measure("half stand still", count, Who::half_stand_still);
        measure("ids of 64 bits", count, Who::ids_of_64_bits);
    }
}
