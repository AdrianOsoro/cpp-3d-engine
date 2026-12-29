#include "core/settle.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/block_state.hpp"

namespace {

constexpr int kFarthestLeaf = 7;  // the game counts no further

enum class Kind : std::uint8_t { other, log, leaves, grass };

Kind kind_of(const BlockState& state) {
    if (state.ends_with("_log") || state.ends_with("_wood") || state.ends_with("_stem") || state.ends_with("_hyphae")) {
        return Kind::log;
    }
    if (state.ends_with("_leaves")) {
        return Kind::leaves;
    }
    return state.name == "grass_block" || state.name == "podzol" || state.name == "mycelium" ? Kind::grass : Kind::other;
}

// Whether light cannot get past this block to grass underneath it.
bool smothers(const BlockState& state) {
    if (state.ends_with("_slab")) {
        return state.get("type", "bottom") != "top";
    }
    if (state.name.ends_with("sandstone")) {
        return true;  // smooth, cut, chiselled and red ones
    }
    if (state.name == "snow") {
        return state.get("layers", "1") != "1";  // grass lives under a single layer only
    }
    if (state.name == "snow_block" || state.name.ends_with("basalt")) {
        return true;
    }
    if (state.ends_with("_stairs")) {
        return state.get("half", "bottom") == "bottom";
    }
    static constexpr std::array kOpaque = std::to_array<std::string_view>({
        "water", "stone", "_bricks", "bricks", "_planks", "_log", "_wood", "cobblestone", "mossy_cobblestone", "andesite", "polished_andesite", "diorite",
        "polished_diorite", "granite", "tuff", "deepslate", "cobbled_deepslate", "_terracotta", "terracotta", "_wool", "_concrete", "dirt", "gravel", "hay_block",
        "polished_granite", "polished_tuff", "polished_deepslate", "polished_blackstone", "blackstone", "smooth_stone", "quartz_block", "smooth_quartz",
        "quartz_pillar", "calcite", "coarse_dirt", "rooted_dirt", "podzol", "mud", "packed_mud", "clay", "sand", "red_sand", "_concrete_powder", "coal_block",
        "iron_block", "bookshelf", "chiseled_quartz_block", "dripstone_block", "_stem", "_hyphae", "crafting_table", "barrel", "bone_block"});
    for (const std::string_view name : kOpaque) {
        if (name.starts_with('_') ? state.ends_with(name) : state.name == name) {
            return true;
        }
    }
    static constexpr std::array<std::string_view, 11> kMoreOpaque{"barrel", "coarse_dirt", "smooth_stone", "calcite", "sand", "bookshelf",
                                                                  "smooth_quartz", "quartz_block", "packed_mud", "grass_block", "podzol"};
    for (const std::string_view name : kMoreOpaque) {
        if (state.name == name) {
            return true;
        }
    }
    return false;
}

// In the live game crops ripen and sugar cane grows to three blocks, so they start that way. Cane that has no water
// beside its foot would break, so it goes.
void ripen(World& world, const std::vector<BlockState>& states) {
    constexpr int kFullHeight = 3;
    std::vector<BlockId> ripe(states.size(), air);
    std::vector<bool> cane(states.size()), wet(states.size());
    for (std::size_t id = 0; id < states.size(); ++id) {
        const BlockState& state = states[id];
        if (state.name == "wheat" || state.name == "carrots" || state.name == "potatoes") {
            ripe[id] = world.id(state.name + "[age=7]");
        } else if (state.name == "beetroots") {
            ripe[id] = world.id("beetroots[age=3]");
        }
        cane[id] = state.name == "sugar_cane";
        wet[id] = state.name == "water" || state.get("waterlogged", "false") == "true" || state.name == "frosted_ice";
    }
    const auto is = [&](const std::vector<bool>& what, int x, int y, int z) {
        const BlockId id = world.get(x, y, z);
        return id < what.size() && what[id];
    };
    const auto can_root = [&](int x, int y, int z) {
        const BlockId soil = world.get(x, y, z);
        return soil < states.size() && states[soil].name != "dirt_path" && (is(wet, x + 1, y, z) || is(wet, x - 1, y, z) || is(wet, x, y, z + 1) || is(wet, x, y, z - 1));
    };
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            for (int y = world.bottom() + 1; y < world.top() - kFullHeight; ++y) {
                const BlockId id = world.get(x, y, z);
                if (id >= states.size()) {
                    continue;
                }
                if (ripe[id] != air) {
                    world.set(x, y, z, ripe[id]);
                } else if (cane[id] && !is(cane, x, y - 1, z)) {
                    const bool stands = can_root(x, y - 1, z);
                    int h = 0;
                    for (; is(cane, x, y + h, z); ++h) {
                        if (!stands) {
                            world.set(x, y + h, z, air);
                        }
                    }
                    for (; stands && h < kFullHeight && world.get(x, y + h, z) == air; ++h) {
                        world.set(x, y + h, z, id);
                    }
                }
            }
        }
    }
}

}  // namespace

void settle_plants(World& world) {
    std::vector<BlockState> states;
    std::vector<Kind> kinds;
    std::vector<bool> smother;
    for (const std::string& text : world.palette().states()) {
        states.emplace_back(text);
        kinds.push_back(kind_of(states.back()));
        smother.push_back(smothers(states.back()));
    }
    const BlockId dirt = world.id("dirt");
    std::map<std::pair<BlockId, int>, BlockId> with_distance;
    const auto leaf = [&](BlockId from, int distance) {
        const auto [entry, is_new] = with_distance.try_emplace({from, distance}, BlockId{0});
        if (is_new) {
            BlockState state = states[from];
            state.properties["distance"] = std::to_string(distance);
            entry->second = world.id(state.text());
        }
        return entry->second;
    };

    ripen(world, states);

    // Spread outwards from every trunk, one step at a time.
    const auto count = kinds.size();
    std::vector<Vec3> edge;
    std::vector<Vec3> all_leaves;
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            for (int y = world.bottom(); y < world.top(); ++y) {
                const BlockId id = world.get(x, y, z);
                if (id == air || id >= count) {
                    continue;
                }
                if (kinds[id] == Kind::log) {
                    edge.push_back({x, y, z});
                } else if (kinds[id] == Kind::leaves) {
                    all_leaves.push_back({x, y, z});
                } else if (kinds[id] == Kind::grass) {
                    const BlockId above = world.get(x, y + 1, z);
                    if (above < count && smother[above]) {
                        world.set(x, y, z, dirt);
                    }
                }
            }
        }
    }
    static constexpr std::array<Vec3, 6> kSides{Vec3{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (int distance = 1; distance <= kFarthestLeaf; ++distance) {
        std::vector<Vec3> next;
        for (const Vec3& from : edge) {
            for (const Vec3& side : kSides) {
                const Vec3 at{from.x + side.x, from.y + side.y, from.z + side.z};
                const BlockId id = world.get(at.x, at.y, at.z);
                if (id < count && kinds[id] == Kind::leaves) {
                    world.set(at.x, at.y, at.z, leaf(id, distance));  // no longer an original id, so never visited twice
                    next.push_back(at);
                }
            }
        }
        edge = std::move(next);
    }
    for (const Vec3& at : all_leaves) {
        const BlockId id = world.get(at.x, at.y, at.z);
        if (id < count) {
            world.set(at.x, at.y, at.z, leaf(id, kFarthestLeaf));
        }
    }
}
