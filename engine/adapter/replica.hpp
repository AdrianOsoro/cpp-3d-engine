// The only place where the engine's side meets the generator's: a finished region of the replica of Victoria (or of the
// invented world) becomes a Region of the engine, and back. Another game writes its own file like this one.
#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/extras.hpp"
#include "core/world.hpp"
#include "engine/adapter/replica_play.hpp"
#include "engine/adapter/replica_rules.hpp"
#include "engine/base/jobs.hpp"
#include "engine/physics/solids.hpp"
#include "engine/view/world_loader.hpp"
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

// What each block state is to someone who walks into it, as in the game: grass and signs are no obstacle.
std::vector<engine::Feel> feels_of(std::span<const std::string> names);

// Regions that engine_export has saved in a folder as X_Z.vox. The world ends where no file is.
class RegionFolder : public engine::WorldSource {
public:
    RegionFolder(std::filesystem::path folder, std::filesystem::path colours) : folder_(std::move(folder)), appearance_(std::move(colours)) {}
    std::optional<engine::Region> load(int x, int z) override;
    std::string name_of_empty() override { return "minecraft:air"; }
    std::vector<std::string> may_become(std::span<const std::string> names) override { return forms_of_all(names); }
    std::shared_ptr<const engine::CellRules> rules_of(std::span<const std::string> names) override { return replica::rules_of(names); }
    engine::HandTable hands_of(std::span<const std::string> names) override { return replica::hands_of(names); }
    std::vector<engine::Look> looks_of(std::span<const std::string> names) override { return appearance_.looks_of(names); }
    std::vector<engine::Feel> feels_of(std::span<const std::string> names) override { return replica::feels_of(names); }
    std::vector<engine::Material> materials() override { return {appearance_.materials().begin(), appearance_.materials().end()}; }

private:
    std::filesystem::path folder_;
    Appearance appearance_;
};

}  // namespace replica
