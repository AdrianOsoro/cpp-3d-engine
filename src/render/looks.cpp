#include "render/looks.hpp"

#include <algorithm>
#include <fstream>
#include <print>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "core/block_state.hpp"
#include "core/world.hpp"

namespace {

Aabb rotated(Aabb box, Dir facing) {
    // Boxes are written for a block facing north and turned clockwise from there.
    for (int i = 0; i < static_cast<int>(facing); ++i) {
        box = {{1 - box.high[2], box.low[1], box.low[0]}, {1 - box.low[2], box.high[1], box.high[0]}};
    }
    return box;
}

Dir dir_of(std::string_view text) {
    for (const Dir d : all_dirs) {
        if (name_of(d) == text) {
            return d;
        }
    }
    return Dir::north;
}

void arms(const BlockState& state, Look& look, float half_width, float low, float high) {
    for (const Dir d : all_dirs) {
        const auto value = state.get(name_of(d), "false");
        if (value != "false" && value != "none") {
            look.boxes.push_back(rotated({{0.5f - half_width, low, 0}, {0.5f + half_width, high, 0.5f}}, d));
        }
    }
}

void shape(const BlockState& state, Look& look) {
    const auto box = [&](float x0, float y0, float z0, float x1, float y1, float z1) {
        look.boxes.push_back({{x0, y0, z0}, {x1, y1, z1}});
    };
    const Dir facing = dir_of(state.get("facing", "north"));
    const bool top_half = state.get("half") == "top";
    const std::string& name = state.name;
    if (state.ends_with("_slab")) {
        const auto type = state.get("type", "bottom");
        if (type == "bottom") {
            box(0, 0, 0, 1, 0.5f, 1);
        } else if (type == "top") {
            box(0, 0.5f, 0, 1, 1, 1);
        }
    } else if (state.ends_with("_stairs")) {
        const float base = top_half ? 0.5f : 0;
        const float step = 0.5f - base;
        box(0, base, 0, 1, base + 0.5f, 1);
        const auto part = [&](float x0, float z0, float x1, float z1) {
            look.boxes.push_back(rotated({{x0, step, z0}, {x1, step + 0.5f, z1}}, facing));
        };
        const auto corner = state.get("shape", "straight");
        if (corner == "outer_left") {
            part(0, 0, 0.5f, 0.5f);
        } else if (corner == "outer_right") {
            part(0.5f, 0, 1, 0.5f);
        } else {
            part(0, 0, 1, 0.5f);
            if (corner == "inner_left") {
                part(0, 0.5f, 0.5f, 1);
            } else if (corner == "inner_right") {
                part(0.5f, 0.5f, 1, 1);
            }
        }
    } else if (state.ends_with("_fence")) {
        box(0.375f, 0, 0.375f, 0.625f, 1, 0.625f);
        arms(state, look, 0.07f, 0.4f, 0.95f);
    } else if (state.ends_with("_fence_gate")) {
        look.boxes.push_back(rotated({{0, 0.3f, 0.43f}, {1, 1, 0.57f}}, facing));
    } else if (state.ends_with("_wall")) {
        if (state.get("up", "true") == "true") {
            box(0.25f, 0, 0.25f, 0.75f, 1, 0.75f);
        }
        arms(state, look, 0.19f, 0, state.get("north") == "tall" || state.get("east") == "tall" ||
                                       state.get("south") == "tall" || state.get("west") == "tall" ? 1 : 0.875f);
    } else if (state.ends_with("glass_pane") || state.ends_with("_bars")) {
        box(0.44f, 0, 0.44f, 0.56f, 1, 0.56f);
        arms(state, look, 0.06f, 0, 1);
    } else if (state.ends_with("_trapdoor")) {
        if (state.get("open") == "true") {
            look.boxes.push_back(rotated({{0, 0, 0.81f}, {1, 1, 1}}, facing));
        } else {
            box(0, top_half ? 0.81f : 0, 0, 1, top_half ? 1 : 0.19f, 1);
        }
    } else if (state.ends_with("_door")) {
        const Dir side = state.get("open") == "true" ? turn(facing, state.get("hinge") == "right" ? -1 : 1) : facing;
        look.boxes.push_back(rotated({{0, 0, 0.81f}, {1, 1, 1}}, side));
    } else if (state.ends_with("_button") || name == "tripwire_hook") {
        look.boxes.push_back(rotated({{0.36f, 0.36f, name == "tripwire_hook" ? 0.6f : 0.88f}, {0.64f, 0.64f, 1}}, facing));
    } else if (state.ends_with("rail")) {
        const auto rising = state.get("shape");
        if (rising.starts_with("ascending_")) {
            // Two steps stand in for the slope.
            const Dir up = dir_of(rising.substr(10));
            look.boxes.push_back(rotated({{0, 0, 0.5f}, {1, 0.25f, 1}}, up));
            look.boxes.push_back(rotated({{0, 0.5f, 0}, {1, 0.75f, 0.5f}}, up));
        } else {
            box(0, 0, 0, 1, 0.0625f, 1);
        }
    } else if (state.ends_with("carpet") || name == "leaf_litter" || name == "lily_pad" || name == "pink_petals" ||
               name == "wildflowers") {
        box(0, 0, 0, 1, 0.0625f, 1);
    } else if (name == "snow") {
        box(0, 0, 0, 1, 0.125f * static_cast<float>(state.get("layers", "1")[0] - '0'), 1);
    } else if (name.starts_with("kelp") || name == "tall_seagrass") {
        box(0.35f, 0, 0.35f, 0.65f, 1, 0.65f);
    } else if (name.ends_with("_coral") || name.ends_with("_coral_fan") || name == "sea_pickle") {
        box(0.2f, 0, 0.2f, 0.8f, name.ends_with("_fan") ? 0.25f : 0.6f, 0.8f);
    } else if (name.ends_with("pressure_plate")) {
        box(0.06f, 0, 0.06f, 0.94f, 0.06f, 0.94f);
    } else if (state.ends_with("_bed")) {
        box(0, 0.19f, 0, 1, 0.56f, 1);
    } else if (state.ends_with("lantern") && name != "sea_lantern" && name != "jack_o_lantern") {
        const float lift = state.get("hanging") == "true" ? 0.1f : 0;
        box(0.31f, lift, 0.31f, 0.69f, lift + 0.55f, 0.69f);
    } else if (state.ends_with("wall_torch")) {
        look.boxes.push_back(rotated({{0.42f, 0.2f, 0.75f}, {0.58f, 0.8f, 0.95f}}, facing));
    } else if (state.ends_with("torch") || state.ends_with("candle")) {
        box(0.42f, 0, 0.42f, 0.58f, 0.63f, 0.58f);
    } else if (state.ends_with("chain") || state.ends_with("lightning_rod") || name == "end_rod") {
        const auto axis = state.get("axis", "y");
        if (axis == "x") {
            box(0, 0.42f, 0.42f, 1, 0.58f, 0.58f);
        } else if (axis == "z") {
            box(0.42f, 0.42f, 0, 0.58f, 0.58f, 1);
        } else {
            box(0.42f, 0, 0.42f, 0.58f, 1, 0.58f);
        }
    } else if (state.ends_with("hanging_sign") || (state.ends_with("_sign") && !state.ends_with("wall_sign")) ||
               (state.ends_with("_banner") && !state.ends_with("wall_banner"))) {
        // Turned by sixteenths; drawn to the nearest quarter.
        const auto sixteenths = state.get("rotation", "");
        const Dir front = sixteenths.empty() ? facing : turn(Dir::south, (std::stoi(std::string(sixteenths)) + 2) / 4);
        const auto part = [&](float x0, float y0, float z0, float x1, float y1, float z1) { look.boxes.push_back(rotated({{x0, y0, z0}, {x1, y1, z1}}, front)); };
        if (state.ends_with("hanging_sign")) {
            part(0.06f, 0, 0.44f, 0.94f, 0.62f, 0.56f);
            part(0, 0.88f, 0.4f, 1, 1, 0.6f);
            part(0.15f, 0.62f, 0.47f, 0.2f, 0.88f, 0.53f);
            part(0.8f, 0.62f, 0.47f, 0.85f, 0.88f, 0.53f);
        } else if (state.ends_with("_sign")) {
            part(0, 0.5f, 0.45f, 1, 1, 0.55f);
            part(0.45f, 0, 0.45f, 0.55f, 0.5f, 0.55f);
        } else {
            part(0.08f, 0, 0.4f, 0.92f, 1, 0.46f);
            part(0.46f, 0, 0.46f, 0.54f, 1, 0.54f);
        }
    } else if (name == "ladder" || state.ends_with("wall_sign") || state.ends_with("wall_banner")) {
        look.boxes.push_back(rotated({{0.03f, state.ends_with("wall_sign") ? 0.28f : 0, 0.88f}, {0.97f, state.ends_with("wall_sign") ? 0.78f : 1, 1}}, facing));
    } else if (name == "vine" || name == "glow_lichen") {
        for (const Dir d : all_dirs) {
            if (state.get(name_of(d)) == "true") {
                look.boxes.push_back(rotated({{0, 0, 0}, {1, 1, 0.07f}}, d));
            }
        }
    } else if (name == "dirt_path" || name == "farmland") {
        box(0, 0, 0, 1, 0.94f, 1);
    } else if (name == "campfire") {
        box(0, 0, 0, 1, 0.44f, 1);
    } else if (name == "chest" || name == "decorated_pot") {
        box(0.06f, 0, 0.06f, 0.94f, 0.88f, 0.94f);
    } else if (name == "flower_pot" || name.starts_with("potted_")) {
        box(0.3f, 0, 0.3f, 0.7f, name == "flower_pot" ? 0.38f : 0.9f, 0.7f);
    } else if (state.ends_with("shelf") && name != "bookshelf" && name != "chiseled_bookshelf") {
        look.boxes.push_back(rotated({{0, 0, 0.69f}, {1, 1, 1}}, facing));
    } else if (name == "bell" || name == "anvil" || name == "grindstone" || name == "stonecutter" || name == "lectern" ||
               name == "enchanting_table" || name == "brewing_stand") {
        box(0.15f, 0, 0.15f, 0.85f, 0.75f, 0.85f);
    } else if (name == "water") {
        if (state.get("level", "0") == "0") {
            box(0, 0, 0, 1, 0.89f, 1);
        }
    } else if (name.ends_with("grass") || name.ends_with("fern") || name.ends_with("tulip") || name == "poppy" ||
               name == "dandelion" || name == "azure_bluet" || name == "oxeye_daisy" || name == "cornflower" ||
               name == "allium" || name == "lily_of_the_valley" || name == "blue_orchid" || name == "wheat" ||
               name == "carrots" || name == "potatoes" || name == "beetroots" || name == "sugar_cane" ||
               name.ends_with("bush") || name == "peony" || name == "lilac" || name == "cobweb" ||
               name == "sunflower" || name == "fire") {
        box(0.25f, 0, 0.25f, 0.75f, 0.75f, 0.75f);
    }
    if (state.ends_with("_sign")) {
        const auto sixteenths = state.get("rotation", "");
        look.writing = static_cast<int>(sixteenths.empty() ? facing : turn(Dir::south, (std::stoi(std::string(sixteenths)) + 2) / 4));
        const bool hanging = state.ends_with("hanging_sign"), wall = !hanging && state.ends_with("wall_sign");
        look.board_low = hanging ? 0 : wall ? 0.28f : 0.5f;
        look.board_high = hanging ? 0.62f : wall ? 0.78f : 1;
    }
    look.full = look.boxes.empty();
}

}  // namespace

std::vector<Look> looks_of(const Palette& palette, const std::filesystem::path& colours) {
    std::ifstream file(colours);
    if (!file) {
        throw std::runtime_error("cannot read " + colours.string());
    }
    std::unordered_map<std::string, std::pair<Colour, Colour>> table;
    std::string name;
    for (Colour top, side; file >> name >> top.r >> top.g >> top.b >> side.r >> side.g >> side.b;) {
        // The sum of light is only right in linear space, so undo the screen's gamma here and redo it at the end.
        const auto linear = [](Colour c) {
            const auto f = [](float v) { return std::pow(v / 255.0f, 2.2f); };
            return Colour{f(c.r), f(c.g), f(c.b)};
        };
        table.emplace(name, std::pair{linear(top), linear(side)});
    }
    std::vector<Look> looks;
    for (const std::string& text : palette.states()) {
        const BlockState state(text);
        Look look;
        if (state.name == "air" || state.name == "light") {
            look.empty = true;
            looks.push_back(look);
            continue;
        }
        // A banner's own texture is only its pole; the cloth has the colour of wool.
        const bool cloth = state.ends_with("_banner");
        const std::string source = cloth ? state.name.substr(0, state.name.find(state.ends_with("_wall_banner") ? "_wall_banner" : "_banner")) + "_wool" : state.name;
        if (const auto found = table.find(source); found != table.end()) {
            look.top = found->second.first;
            look.side = found->second.second;
        } else {
            std::println(stderr, "renderer: no colour for {}", state.name);
        }
        const auto axis = state.get("axis", "y");
        if (axis != "y") {
            look.top = look.side;
        }
        if (state.name.contains("glass")) {
            look.opacity = 0.45f;
        } else if (state.name == "water") {
            look.opacity = 0.62f;
            look.top = look.side = {0.05f, 0.17f, 0.3f};
        }
        look.glows = state.name.contains("lantern") || state.name.contains("torch") || state.name == "glowstone" ||
                     state.name == "shroomlight" || state.name == "lava" || state.name.contains("froglight") ||
                     (state.name.contains("campfire") && state.get("lit") != "false") || state.name == "fire" ||
                     (state.name.contains("candle") && state.get("lit") == "true") || state.name == "jack_o_lantern" ||
                     state.name == "end_rod";
        if (look.glows) {
            look.top = look.side = Colour{1.6f, 0.95f, 0.4f};
            if (state.name == "sea_lantern") {
                look.top = look.side = Colour{1.1f, 1.3f, 1.3f};
            }
        }
        shape(state, look);
        looks.push_back(std::move(look));
    }
    return looks;
}
