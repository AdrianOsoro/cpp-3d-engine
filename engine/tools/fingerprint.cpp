// What the land and a pile of bodies come out as, in one number each: engine_fingerprint FILE...   (regions, made by engine_export)
// Every build and every computer must say the same: with other switches, another compiler, any number of threads. scripts/fastest.sh compares them.
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <print>
#include <span>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/base/bytes.hpp"
#include "engine/base/jobs.hpp"
#include "engine/view/levels.hpp"
#include "engine/voxel/cell_light.hpp"
#include "engine/voxel/region_file.hpp"

using namespace engine;

namespace {

class Mixed {
public:
    template <typename T>
    void add(std::span<const T> all) {
        static_assert(std::has_unique_object_representations_v<T>, "what lies between the members is chance");
        add(all.size());
        add(checksum({reinterpret_cast<const std::uint8_t*>(all.data()), all.size_bytes()}));
    }
    void add(std::uint64_t number) { so_far_ = (so_far_ ^ number) * 0x100000001b3; }
    std::uint64_t all() const { return so_far_; }

private:
    std::uint64_t so_far_ = 0xcbf29ce484222325;
};

std::uint64_t cells_of(const Region& region) {
    Mixed mixed;
    for (const PackedSection& section : region.sections) {
        mixed.add(std::span<const std::uint8_t>(section.bytes()));
    }
    return mixed.all();
}

std::uint64_t meshes_of(const Region& region, const LookTable& near, const LookTable& far, Jobs& jobs) {
    const Levels levels(region, near, far, jobs);
    Mixed mixed;
    for (int i = 0; i < kLevels; ++i) {
        for (const Mesh& mesh : levels.level(i).meshes) {
            mixed.add(std::span<const Vertex>(mesh.vertices));
            mixed.add(std::span<const std::uint32_t>(mesh.starts));
            mixed.add(static_cast<std::uint64_t>(mesh.shading.low()));
            mixed.add(mesh.shading.words());
        }
    }
    return mixed.all();
}

// In a box that goes through the region, as it does with someone who walks.
std::uint64_t light_of(const Region& region, const LookTable& looks) {
    const Box3 box = region.box();
    CellLight light(looks, {8, 8, 8});
    Mixed mixed;
    auto texels = std::make_unique<std::array<std::uint8_t, 4 * kSectionCells>>();
    for (int step = 0; step < 4; ++step) {
        const Int3 low = box.low + Int3{2 * step, 0, step};
        light.move(low);
        for (std::size_t i = 0; i < box.size(); ++i) {
            if (light.contains(box.place(i))) {
                light.put(box.place(i), &region.sections[i]);
            }
        }
        light.spread();
        for (int i = 0; i < 8 * 8 * 8; ++i) {
            light.write(low + Int3{i % 8, i / 64, i / 8 % 8}, *texels);
            mixed.add(std::span<const std::uint8_t>(*texels));
        }
    }
    return mixed.all();
}

}  // namespace

int main(int argc, char** argv) {
    replica::Appearance appearance(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    Jobs jobs;
    for (int i = 1; i < argc; ++i) {
        const Region region = RegionFile(argv[i]).everything();
        const std::vector<Look> looks = appearance.looks_of(region.names);
        const LookTable near(looks), far(far_looks(looks));
        std::println("{}: cells {:016x}, meshes {:016x}, light {:016x}", std::filesystem::path(argv[i]).filename().string(), cells_of(region), meshes_of(region, near, far, jobs), light_of(region, near));
    }
}
