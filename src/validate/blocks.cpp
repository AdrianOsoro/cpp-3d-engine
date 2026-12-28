#include "validate/blocks.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

using Names = std::initializer_list<std::string_view>;

bool one_of(std::string_view name, Names names) { return std::ranges::find(names, name) != names.end(); }
bool ends_with_any(std::string_view name, Names ends) {
    return std::ranges::any_of(ends, [&](std::string_view end) { return name.ends_with(end); });
}

// Solid, but smaller than its cell. Everything else that is solid is a cube.
bool is_partial(std::string_view name) {
    if (one_of(name, {"sea_lantern", "jack_o_lantern", "bookshelf", "chiseled_bookshelf"})) {
        return false;
    }
    return ends_with_any(name, {"_slab", "_stairs", "_wall", "_fence", "_fence_gate", "_door", "_trapdoor", "_pane", "_bars", "_chain", "lantern", "_leaves",
                                "_bed", "_banner", "_sign", "_plate", "_rod", "cake", "chest", "anvil", "cauldron", "_shelf", "_egg", "_bud", "_cluster",
                                "_statue", "sculk_sensor"}) ||
           one_of(name, {"bell", "brewing_stand", "cactus", "campfire", "soul_campfire", "composter", "conduit", "daylight_detector", "decorated_pot", "dirt_path",
                         "enchanting_table", "end_portal_frame", "farmland", "grindstone", "hopper", "honey_block", "lectern", "stonecutter", "bamboo",
                         "pointed_dripstone", "sulfur_spike", "piston", "sticky_piston", "piston_head", "moving_piston", "sculk_shrieker", "dried_ghast"});
}

std::uint8_t glow_of(const BlockState& s) {
    const std::string_view n = s.name;
    const bool lit = s.get("lit") == "true";
    if (one_of(n, {"sea_lantern", "glowstone", "shroomlight", "jack_o_lantern", "lantern", "beacon", "lava", "fire", "end_gateway", "end_portal", "conduit", "lava_cauldron", "light"}) ||
        n.ends_with("froglight") || n.ends_with("copper_lantern") || (n == "redstone_lamp" && lit) || (n == "campfire" && s.get("lit", "true") == "true")) {
        return 15;
    }
    if (n.ends_with("copper_bulb")) {
        return !lit ? 0 : n.contains("oxidized") ? 4 : n.contains("weathered") ? 8 : n.contains("exposed") ? 12 : 15;
    }
    if (one_of(n, {"torch", "wall_torch", "copper_torch", "copper_wall_torch", "end_rod"}) || ((n == "cave_vines" || n == "cave_vines_plant") && s.get("berries") == "true")) {
        return 14;
    }
    if (lit && (n == "furnace" || n == "smoker" || n == "blast_furnace")) {
        return 13;
    }
    if (lit && (n == "candle" || n.ends_with("_candle"))) {
        return static_cast<std::uint8_t>(3 * (s.get("candles", "1")[0] - '0'));
    }
    if (one_of(n, {"soul_torch", "soul_wall_torch", "soul_lantern", "soul_fire", "crying_obsidian"}) || (n == "soul_campfire" && s.get("lit", "true") == "true")) {
        return 10;
    }
    if (one_of(n, {"glow_lichen", "enchanting_table", "ender_chest"}) || (n == "redstone_torch" && s.get("lit", "true") == "true")) {
        return 7;
    }
    if (n == "sea_pickle" && s.get("waterlogged", "true") == "true") {
        return static_cast<std::uint8_t>(3 + 3 * (s.get("pickles", "1")[0] - '0'));
    }
    return n == "amethyst_cluster" ? 5 : n == "magma_block" ? 3 : lit && n.ends_with("candle_cake") ? 3 : 0;
}

void shape(Block& b) {
    const std::string_view n = b.state.name;
    const auto bottom_top = [&](bool top) { b.whole |= top ? kUp : kDown; };
    if (b.cube) {
        b.whole = kAllSides;
    } else if (n.ends_with("_slab")) {
        const auto type = b.state.get("type", "bottom");
        type == "double" ? void(b.whole = kAllSides) : bottom_top(type == "top");
    } else if (n.ends_with("_stairs")) {
        bottom_top(b.state.get("half", "bottom") == "top");
        const Dir facing = dir_of(b.state.get("facing"));
        const auto corner = b.state.get("shape", "straight");
        if (!corner.starts_with("outer")) {
            b.whole |= side_of(facing);
        }
        if (corner.starts_with("inner")) {
            b.whole |= side_of(turn(facing, corner == "inner_left" ? -1 : 1));
        }
    } else if (n == "farmland" || n == "dirt_path" || n == "composter" || n.ends_with("campfire")) {
        b.whole = kDown;
    } else if (n == "snow" && b.state.get("layers", "1") == "8") {
        b.whole = kAllSides;
    } else if (n == "hopper") {
        b.whole = kUp;
    }
    b.centre = b.whole & (kUp | kDown);
    const bool upright = b.state.get("axis", "y") == "y" && one_of(b.state.get("facing", "up"), {"up", "down"});
    if (ends_with_any(n, {"_wall", "_fence", "_pane", "_bars"}) || (ends_with_any(n, {"_chain", "_rod"}) && upright) || n == "scaffolding") {
        b.centre = kUp | kDown;
    } else if (n.ends_with("_fence_gate")) {
        b.centre = kUp;
    } else if (n.ends_with("_trapdoor") && b.state.get("open", "false") == "false") {
        b.centre = b.state.get("half", "bottom") == "top" ? kUp : kDown;
    } else if (n.ends_with("anvil") || n == "hopper") {
        b.centre |= kDown;
    }
    const bool clear = n.ends_with("glass") ? n != "tinted_glass" : one_of(n, {"ice", "frosted_ice", "slime_block", "honey_block", "barrier", "beacon", "spawner", "mangrove_roots"}) || n.ends_with("copper_grate");
    // The game lets light past every other shape, however full its faces are (useShapeForLightOcclusion in its code).
    const bool shades = b.cube || ends_with_any(n, {"_slab", "_stairs"}) || one_of(n, {"farmland", "dirt_path", "snow"});
    b.dark = clear || !shades ? 0 : b.whole;
    b.dims = b.leaves || b.water ? 1 : 0;
}

}  // namespace

Dir dir_of(std::string_view name) {
    for (const Dir d : all_dirs) {
        if (name_of(d) == name) {
            return d;
        }
    }
    return Dir::north;
}

BlockBook::BlockBook(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) {
        throw std::runtime_error("cannot read " + file.string());
    }
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string name, flags;
        words >> name >> flags;
        Entry entry;
        entry.solid = flags.contains('s');
        entry.washed = flags.contains('w');
        entry.replaceable = flags.contains('r');
        entry.keeps_farmland = flags.contains('f');
        for (std::string property; words >> property;) {
            const auto equals = property.find('=');
            std::istringstream list(property.substr(equals + 1));
            auto& values = entry.properties[property.substr(0, equals)];
            for (std::string value; std::getline(list, value, ',');) {
                values.push_back(value);
            }
        }
        entries_.emplace(std::move(name), std::move(entry));
    }
}

const BlockBook::Entry* BlockBook::find(std::string_view name) const {
    const auto found = entries_.find(name);
    return found == entries_.end() ? nullptr : &found->second;
}

std::string BlockBook::complaint(const BlockState& state) const {
    const Entry* entry = find(state.name);
    if (entry == nullptr) {
        return "no block is called " + state.name;
    }
    for (const auto& [key, value] : state.properties) {
        const auto known = entry->properties.find(key);
        if (known == entry->properties.end()) {
            return std::format("{} has no {}", state.name, key);
        }
        if (std::ranges::find(known->second, value) == known->second.end()) {
            return std::format("{} cannot have {}={}", state.name, key, value);
        }
    }
    return "";
}

std::vector<Block> blocks_of(const Palette& palette, const BlockBook& book) {
    std::vector<Block> blocks;
    for (const std::string& text : palette.states()) {
        Block b(text);
        const std::string_view n = b.state.name;
        static const BlockBook::Entry kUnknown{.solid = true, .properties = {}};
        const BlockBook::Entry* entry = book.find(n);
        if (entry == nullptr) {
            entry = &kUnknown;
        }
        const bool plant_in_water = one_of(n, {"kelp", "kelp_plant", "seagrass", "tall_seagrass", "bubble_column"});
        b.solid = entry->solid;
        b.replaceable = entry->replaceable;
        b.keeps_farmland = entry->keeps_farmland;
        b.leaves = n.ends_with("_leaves");
        b.cube = b.solid && !is_partial(n);
        b.water = n == "water" || plant_in_water || b.state.get("waterlogged") == "true";
        b.lava = n == "lava";
        // Blocks that can hold water take in only a source, never a flow.
        b.washed = entry->washed && !b.water && !b.lava && !entry->properties.contains("waterlogged");
        if (n == "water" || n == "lava") {
            b.flow = std::stoi(std::string(b.state.get("level", "0")));
        }
        b.glow = glow_of(b.state);
        shape(b);
        blocks.push_back(std::move(b));
    }
    return blocks;
}
