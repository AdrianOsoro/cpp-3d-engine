// The only place where the engine's side meets the generator's: a finished region of the replica of Victoria (or of the
// invented world) becomes a Region of the engine, and back. Another game writes its own file like this one.
#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/extras.hpp"
#include "core/world.hpp"
#include "engine/base/jobs.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/region_file.hpp"

namespace replica {

// Blocks at their true places, the names of all block states, and what is written on signs, banners and lecterns.
engine::Region region_of(const World& world, engine::Jobs& jobs);

struct Restored {
    Palette palette;
    Grid grid;
    std::vector<PlacedExtra> extras;
};
// Exactly what region_of() was given. Throws std::runtime_error if the region did not come from there.
Restored restore(const engine::Region& region);

// Shapes and colours of block states, taken over from src/render. All regions share one list of materials.
class Appearance {
public:
    explicit Appearance(std::filesystem::path colours) : colours_(std::move(colours)) {}  // config/block_colours.txt
    std::vector<engine::Look> looks_of(std::span<const std::string> names);               // looks[id] for names[id]
    std::span<const engine::Material> materials() const { return materials_; }

private:
    std::uint16_t material(const engine::Material& wanted);

    std::filesystem::path colours_;
    std::vector<engine::Material> materials_;
};

}  // namespace replica
