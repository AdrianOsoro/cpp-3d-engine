#include "core/connect.hpp"

#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/block_state.hpp"

namespace {

enum class Kind : std::uint8_t { other, sturdy, stairs, fence, gate, wall, pane };

struct Info {
    Kind kind = Kind::other;
    bool wooden = false;
    bool top = false;
    Dir facing = Dir::north;
};

std::optional<Dir> parse_dir(std::string_view text) {
    for (const Dir d : all_dirs) {
        if (name_of(d) == text) {
            return d;
        }
    }
    return std::nullopt;
}

bool contains_any(std::string_view name, std::initializer_list<std::string_view> parts) {
    for (const auto part : parts) {
        if (name.contains(part)) {
            return true;
        }
    }
    return false;
}

Info classify(const BlockState& state) {
    Info info;
    const std::string_view name = state.name;
    info.facing = parse_dir(state.get("facing")).value_or(Dir::north);
    if (state.ends_with("_stairs")) {
        info.kind = Kind::stairs;
        info.top = state.get("half") == "top";
    } else if (state.ends_with("_fence_gate")) {
        info.kind = Kind::gate;
    } else if (state.ends_with("_fence")) {
        info.kind = Kind::fence;
        info.wooden = name != "nether_brick_fence";
    } else if (state.ends_with("_wall")) {
        info.kind = Kind::wall;
    } else if (state.ends_with("glass_pane") || state.ends_with("_bars")) {
        info.kind = Kind::pane;
    } else if (!contains_any(name, {"slab", "leaves", "carpet", "torch", "lantern", "chain", "door", "vine", "ladder",
                                    "sign", "rail", "water", "lava", "air", "flower", "tulip", "poppy", "dandelion",
                                    "bluet", "daisy", "cornflower", "allium", "grass", "fern", "bush", "bed", "candle",
                                    "banner", "pot", "chest", "campfire", "head", "crop", "wheat", "carrots",
                                    "potatoes", "beetroots", "rod", "bell", "anvil", "lectern", "cauldron", "hopper",
                                    "path", "farmland", "snow", "petals", "button", "plate", "cobweb", "lily",
                                    "sugar_cane", "roots", "sprouts", "composter", "grindstone", "stonecutter",
                                    "brewing", "enchanting", "melon", "pumpkin", "litter", "peony", "lilac", "orchid",
                                    "dripstone", "egg", "propagule", "sapling", "scaffolding", "shelf", "cake",
                                    "lichen", "clump", "pickle", "kelp", "seagrass", "fire", "statue", "wildflowers",
                                    "moss_carpet", "shroom", "dripleaf", "heavy_core"}) ||
               name == "grass_block" || name == "snow_block" || name == "bedrock" || name == "bookshelf" ||
               name == "chiseled_bookshelf" || name == "shroomlight") {
        info.kind = Kind::sturdy;
    }
    return info;
}

}  // namespace

bool is_sturdy(std::string_view state) { return classify(BlockState(state)).kind == Kind::sturdy; }

void connect_blocks(World& world) {
    std::vector<BlockState> states;
    std::vector<Info> infos;
    for (const std::string& text : world.palette().states()) {
        states.emplace_back(text);
        infos.push_back(classify(states.back()));
    }
    const std::size_t original = states.size();
    const auto info_at = [&](int x, int y, int z) -> const Info& {
        const BlockId id = world.get(x, y, z);
        return infos[id];
    };
    std::map<std::pair<BlockId, int>, BlockId> known;
    struct Change {
        int x, y, z;
        BlockId to;
    };
    std::vector<Change> changes;

    // The variant number says which arms or shape are set, so each distinct state is written out only once.
    const auto change = [&](int x, int y, int z, BlockId from, int variant, auto&& edit) {
        const auto [entry, is_new] = known.try_emplace({from, variant}, BlockId{0});
        if (is_new) {
            BlockState state = states[from];
            edit(state);
            entry->second = world.id(state.text());
        }
        if (entry->second != from) {
            changes.push_back({x, y, z, entry->second});
        }
    };

    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            for (int y = world.bottom(); y < world.top(); ++y) {
                const BlockId id = world.get(x, y, z);
                if (id == air || id >= original) {
                    continue;
                }
                const Info& me = infos[id];
                if (me.kind == Kind::fence || me.kind == Kind::pane || me.kind == Kind::wall) {
                    int arms = 0;
                    for (const Dir d : all_dirs) {
                        const Info& other = info_at(x + dx(d), y, z + dz(d));
                        bool joins = other.kind == Kind::sturdy;
                        // A stair joins only with its full back.
                        joins |= other.kind == Kind::stairs && other.facing == opposite(d);
                        if (other.kind == Kind::gate) {
                            joins |= me.kind != Kind::pane && (static_cast<int>(other.facing) & 1) != (static_cast<int>(d) & 1);
                        }
                        joins |= me.kind == Kind::fence && other.kind == Kind::fence && me.wooden == other.wooden;
                        joins |= me.kind != Kind::fence && (other.kind == Kind::wall || other.kind == Kind::pane);
                        if (joins) {
                            arms |= 1 << static_cast<int>(d);
                        }
                    }
                    if (me.kind != Kind::wall) {
                        change(x, y, z, id, arms, [&](BlockState& state) {
                            for (const Dir d : all_dirs) {
                                state.properties[std::string(name_of(d))] = (arms >> static_cast<int>(d)) & 1 ? "true" : "false";
                            }
                        });
                        continue;
                    }
                    const Info& above = info_at(x, y + 1, z);
                    const bool covered = above.kind == Kind::sturdy || above.kind == Kind::wall;
                    const bool straight = arms == 0b0101 || arms == 0b1010;
                    const bool post = !straight || (world.get(x, y + 1, z) != air && above.kind != Kind::sturdy);
                    change(x, y, z, id, arms | (covered ? 16 : 0) | (post ? 32 : 0), [&](BlockState& state) {
                        for (const Dir d : all_dirs) {
                            state.properties[std::string(name_of(d))] =
                                (arms >> static_cast<int>(d)) & 1 ? (covered ? "tall" : "low") : "none";
                        }
                        state.properties["up"] = post ? "true" : "false";
                    });
                } else if (me.kind == Kind::stairs) {
                    const auto matches = [&](Dir d) {
                        const Info& other = info_at(x + dx(d), y, z + dz(d));
                        return other.kind == Kind::stairs && other.top == me.top;
                    };
                    const auto facing_at = [&](Dir d) { return info_at(x + dx(d), y, z + dz(d)).facing; };
                    // Same rule as the game: a neighbour with the same facing on that side keeps the stair straight.
                    const auto free_side = [&](Dir d) { return !matches(d) || facing_at(d) != me.facing; };
                    std::string_view shape = "straight";
                    int variant = 0;
                    if (matches(me.facing)) {
                        const Dir behind = facing_at(me.facing);
                        if (((static_cast<int>(behind) ^ static_cast<int>(me.facing)) & 1) != 0 && free_side(opposite(behind))) {
                            const bool left = behind == turn(me.facing, -1);
                            shape = left ? "outer_left" : "outer_right";
                            variant = left ? 1 : 2;
                        }
                    }
                    if (variant == 0 && matches(opposite(me.facing))) {
                        const Dir front = facing_at(opposite(me.facing));
                        if (((static_cast<int>(front) ^ static_cast<int>(me.facing)) & 1) != 0 && free_side(front)) {
                            const bool left = front == turn(me.facing, -1);
                            shape = left ? "inner_left" : "inner_right";
                            variant = left ? 3 : 4;
                        }
                    }
                    change(x, y, z, id, variant, [&](BlockState& state) { state.properties["shape"] = shape; });
                }
            }
        }
    }
    for (const Change& c : changes) {
        world.set(c.x, c.y, c.z, c.to);
    }
}
