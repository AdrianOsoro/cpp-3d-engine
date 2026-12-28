#include "validate/lamp_light.hpp"

#include <algorithm>
#include <array>
#include <string>

#include "core/block_state.hpp"

int light_from(std::string_view text) {
    const BlockState state(text);
    const std::string_view name = state.name;
    const bool lit = state.get("lit", "true") == "true";
    if (name.ends_with("candle") || name.ends_with("candle_cake")) {
        return state.get("lit", "false") == "true" ? 3 * std::max(1, state.get("candles", "1").front() - '0') : 0;
    }
    if (name == "sea_pickle") {
        return state.get("waterlogged") == "true" ? 3 + 3 * (state.get("pickles", "1").front() - '0') : 0;
    }
    if (name == "furnace" || name == "smoker" || name == "blast_furnace") {
        return state.get("lit", "false") == "true" ? 13 : 0;
    }
    if (name.ends_with("copper_bulb")) {
        return state.get("lit", "false") != "true" ? 0 : name.contains("oxidized") ? 4 : name.contains("weathered") ? 8 : name.contains("exposed") ? 12 : 15;
    }
    if (name == "redstone_lamp") {
        return state.get("lit", "false") == "true" ? 15 : 0;
    }
    if (name == "campfire") {
        return lit ? 15 : 0;
    }
    if (name == "soul_campfire" || name == "soul_lantern" || name == "soul_fire" || name.starts_with("soul_torch") || name == "soul_wall_torch") {
        return 10;
    }
    if (name == "sea_lantern" || name == "glowstone" || name == "shroomlight" || name == "jack_o_lantern" || name == "beacon" || name == "lava" || name == "fire" || name.ends_with("froglight") || name.ends_with("lantern")) {
        return 15;
    }
    if (name == "torch" || name == "wall_torch" || name == "end_rod" || name.ends_with("copper_torch") || name.ends_with("copper_wall_torch")) {
        return 14;
    }
    return name == "light" ? 15 : name == "glow_lichen" || name == "enchanting_table" ? 7 : name == "magma_block" ? 3 : name == "amethyst_cluster" ? 5 : name == "brewing_stand" ? 1 : 0;
}

bool stops_light(std::string_view text) {
    const BlockState state(text);
    const std::string_view name = state.name;
    if (name == "tinted_glass") {
        return true;
    }
    static constexpr std::array<std::string_view, 45> kOpen{
        "air", "glass", "glass_pane", "_door", "_trapdoor", "_fence", "_fence_gate", "_bars", "_wall", "_carpet", "_bed", "torch", "candle", "cake", "chain", "ladder", "vine", "_leaves", "_sign", "_banner",
        "_button", "_plate", "lever", "hook", "rail", "campfire", "chest", "cauldron", "anvil", "grindstone", "stonecutter", "lectern", "brewing_stand", "hopper", "bell", "end_rod", "fern", "_bush", "_shelf",
        "pot", "pickle", "composter", "bamboo", "enchanting_table", "shulker_box"};
    if (std::ranges::any_of(kOpen, [&](std::string_view part) { return name.ends_with(part); }) || name.starts_with("potted_") || (name.ends_with("lantern") && name != "sea_lantern" && name != "jack_o_lantern")) {
        return false;
    }
    if (name.ends_with("_slab")) {
        return state.get("type", "bottom") == "double";
    }
    static constexpr std::array<std::string_view, 24> kPlants{"grass", "tulip", "poppy", "dandelion", "daisy", "bluet", "allium", "orchid", "cornflower", "azalea", "lichen", "petals", "wheat", "carrots", "potatoes", "beetroots",
                                                              "water", "snow", "roots", "cluster", "cobweb", "wildflowers", "sapling", "light"};
    return name.ends_with("_stairs") ? false : !std::ranges::any_of(kPlants, [&](std::string_view part) { return name.ends_with(part); });
}

LampLight::LampLight(const World& world, Vec3 low, Vec3 high)
    : low_(low), high_(high), level_(static_cast<std::size_t>(high.x - low.x + 1) * static_cast<std::size_t>(high.y - low.y + 1) * static_cast<std::size_t>(high.z - low.z + 1)) {
    std::vector<int> emits;
    std::vector<bool> opaque;
    for (const std::string& state : world.palette().states()) {
        emits.push_back(light_from(state));
        opaque.push_back(stops_light(state));
    }
    std::array<std::vector<Vec3>, 16> waiting;
    for (int y = low.y; y <= high.y; ++y) {
        for (int z = low.z; z <= high.z; ++z) {
            for (int x = low.x; x <= high.x; ++x) {
                if (const int e = emits[world.get(x, y, z)]; e > 0) {
                    waiting[static_cast<std::size_t>(e)].push_back({x, y, z});
                    level_[index(x, y, z)] = static_cast<std::uint8_t>(e);
                }
            }
        }
    }
    static constexpr std::array<Vec3, 6> kSides{Vec3{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (std::size_t level = 15; level > 1; --level) {
        for (std::size_t n = 0; n < waiting[level].size(); ++n) {
            const Vec3 at = waiting[level][n];
            if (level_[index(at.x, at.y, at.z)] != level) {
                continue;
            }
            for (const Vec3& side : kSides) {
                const Vec3 to{at.x + side.x, at.y + side.y, at.z + side.z};
                if (within(to.x, to.y, to.z) && !opaque[world.get(to.x, to.y, to.z)] && level_[index(to.x, to.y, to.z)] + 1U < level) {
                    level_[index(to.x, to.y, to.z)] = static_cast<std::uint8_t>(level - 1);
                    waiting[level - 1].push_back(to);
                }
            }
        }
    }
}

int LampLight::at(int x, int y, int z) const { return within(x, y, z) ? level_[index(x, y, z)] : 0; }
