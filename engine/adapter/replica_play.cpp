#include "engine/adapter/replica_play.hpp"

#include <algorithm>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "core/block_state.hpp"
#include "core/connect.hpp"
#include "core/world.hpp"

namespace replica {

namespace {

using engine::CellId;
using engine::HandKind;
using engine::Int3;
using engine::Placing;
using engine::Side;

constexpr std::string_view kShapes[]{"straight", "outer_left", "outer_right", "inner_left", "inner_right"};
constexpr std::size_t kFenceForms = 16, kWallForms = 64, kStairForms = 5;

std::string text_of(const BlockState& state) { return "minecraft:" + state.text(); }

bool is_one_of(std::string_view name, std::initializer_list<std::string_view> all) { return std::ranges::find(all, name) != all.end(); }
bool ends_with_any(std::string_view name, std::initializer_list<std::string_view> ends) {
    return std::ranges::any_of(ends, [&](std::string_view end) { return name.ends_with(end); });
}

bool is_stairs(const BlockState& s) { return s.ends_with("_stairs"); }
bool is_trapdoor(const BlockState& s) { return s.ends_with("_trapdoor"); }
bool is_door(const BlockState& s) { return s.ends_with("_door"); }
bool is_gate(const BlockState& s) { return s.ends_with("_fence_gate"); }
bool is_fence(const BlockState& s) { return s.ends_with("_fence"); }
bool is_pane(const BlockState& s) { return s.ends_with("glass_pane") || s.ends_with("_bars"); }
bool is_wall(const BlockState& s) { return s.ends_with("_wall"); }
bool is_bed(const BlockState& s) { return s.ends_with("_bed"); }
bool is_standing_sign(const BlockState& s) { return s.ends_with("_sign") && !s.ends_with("_hanging_sign") && !s.ends_with("_wall_sign"); }
bool is_wall_sign(const BlockState& s) { return s.ends_with("_wall_sign"); }
bool is_torch(const BlockState& s) { return is_one_of(s.name, {"torch", "soul_torch", "redstone_torch", "copper_torch"}); }
bool is_wall_torch(const BlockState& s) { return s.ends_with("wall_torch"); }

void set(BlockState& state, std::string_view key, std::string_view value) { state.properties.insert_or_assign(std::string(key), std::string(value)); }
void set_if_there(BlockState& state, std::string_view key, std::string_view value) {
    if (const auto found = state.properties.find(key); found != state.properties.end()) {
        found->second = value;
    }
}

std::string_view direction(std::size_t quarter) { return name_of(static_cast<Dir>(quarter & 3)); }
std::size_t quarter_of(std::string_view direction_name) {
    const auto found = std::ranges::find_if(all_dirs, [&](Dir d) { return name_of(d) == direction_name; });
    return found == std::end(all_dirs) ? 0 : static_cast<std::size_t>(found - std::begin(all_dirs));
}
bool is_level(Side side) { return side != Side::up && side != Side::down; }
std::size_t quarter_of(Side side) { return static_cast<std::size_t>(std::ranges::find(engine::kQuarters, side) - engine::kQuarters.begin()); }

// "wall_torch" for "torch", "oak_wall_sign" for "oak_sign", and back.
BlockState on_wall(const BlockState& standing) {
    BlockState out = standing;
    const std::size_t at = standing.name.rfind(is_torch(standing) ? "torch" : "sign");
    out.name.insert(at, "wall_");
    out.properties.erase("rotation");
    set(out, "facing", "north");
    return out;
}
BlockState off_wall(const BlockState& hanging) {
    BlockState out = hanging;
    out.name.erase(hanging.name.rfind("wall_"), 5);
    out.properties.erase("facing");
    if (is_wall_sign(hanging)) {
        set(out, "rotation", "0");
    }
    return out;
}

// The one form in which a block is kept in the row.
BlockState held_form(BlockState s) {
    if (is_wall_sign(s) || is_wall_torch(s)) {
        s = off_wall(s);
    }
    for (const auto& [key, value] : std::initializer_list<std::pair<std::string_view, std::string_view>>{
             {"facing", "north"}, {"shape", "straight"}, {"open", "false"}, {"powered", "false"}, {"lit", "false"}, {"waterlogged", "false"}, {"in_wall", "false"},
             {"occupied", "false"}, {"hinge", "left"}, {"axis", "y"}, {"rotation", "0"}, {"distance", "1"}, {"face", "floor"}, {"part", "foot"}}) {
        if (!(key == "shape" && !is_stairs(s)) && !(key == "lit" && !s.ends_with("furnace") && s.name != "smoker")) {
            set_if_there(s, key, value);
        }
    }
    if (is_stairs(s) || is_trapdoor(s)) {
        set(s, "half", "bottom");
    } else if (is_door(s)) {
        set(s, "half", "lower");
    } else if (s.ends_with("_slab")) {
        set(s, "type", "bottom");
    } else if (is_fence(s) || is_pane(s) || is_wall(s)) {
        for (const Dir d : all_dirs) {
            set(s, name_of(d), is_wall(s) ? "none" : "false");
        }
        if (is_wall(s)) {
            set(s, "up", "true");
        }
    }
    return s;
}

// How the held form is put down there, or nothing if it cannot be.
std::optional<BlockState> put_form(BlockState s, const Placing& p) {
    const std::string_view ahead = direction(p.quarter), towards = direction(p.quarter + 2);  // the latter looks at the player
    if (is_torch(s) || is_standing_sign(s)) {
        if (p.side == Side::down) {
            return std::nullopt;
        }
        if (is_level(p.side)) {
            s = on_wall(s);
            set(s, "facing", direction(quarter_of(p.side)));
        } else if (is_standing_sign(s)) {
            set(s, "rotation", std::to_string(p.quarter * 4));  // 0 faces south, to whoever looks north; then on by quarters
        }
    } else if (s.name == "ladder") {
        if (!is_level(p.side)) {
            return std::nullopt;
        }
        set(s, "facing", direction(quarter_of(p.side)));
    } else if (is_stairs(s)) {
        set(s, "facing", ahead);
        set(s, "half", p.upper ? "top" : "bottom");
    } else if (s.ends_with("_slab")) {
        set(s, "type", p.upper ? "top" : "bottom");
    } else if (is_trapdoor(s)) {
        set(s, "facing", is_level(p.side) ? direction(quarter_of(p.side)) : towards);
        set(s, "half", p.upper ? "top" : "bottom");
    } else if (is_door(s) || is_gate(s) || is_bed(s)) {
        set(s, "facing", ahead);
    } else if (s.properties.contains("face")) {
        set(s, "face", is_level(p.side) ? "wall" : p.side == Side::up ? "floor" : "ceiling");
        set(s, "facing", is_level(p.side) ? direction(quarter_of(p.side)) : ahead);
    } else if (s.properties.contains("axis")) {
        set(s, "axis", std::array{"x", "y", "z"}[static_cast<std::size_t>(engine::axis_of(p.side))]);
    } else {
        set_if_there(s, "facing", towards);
    }
    return s;
}

BlockState fence_form(BlockState s, std::size_t arms) {
    for (std::size_t quarter = 0; quarter < 4; ++quarter) {
        set(s, direction(quarter), (arms >> quarter & 1) != 0 ? "true" : "false");
    }
    return s;
}
// arms, then 16 if something lies on it, and 32 if it has a post
BlockState wall_form(BlockState s, std::size_t variant) {
    for (std::size_t quarter = 0; quarter < 4; ++quarter) {
        set(s, direction(quarter), (variant >> quarter & 1) == 0 ? "none" : (variant & 16) != 0 ? "tall" : "low");
    }
    set(s, "up", (variant & 32) != 0 ? "true" : "false");
    return s;
}
BlockState stair_form(BlockState s, std::size_t shape) {
    set(s, "shape", kShapes[shape]);
    return s;
}

template <typename Take>  // Take(BlockState)
void each_joined(const BlockState& s, Take take) {
    const auto all = [&](std::size_t count, auto form) {
        for (std::size_t i = 0; i < count; ++i) {
            take(form(s, i));
        }
    };
    if (is_fence(s) || is_pane(s)) {
        all(kFenceForms, fence_form);
    } else if (is_wall(s)) {
        all(kWallForms, wall_form);
    } else if (is_stairs(s)) {
        all(kStairForms, stair_form);
    }
}

std::optional<BlockState> clicked(BlockState s) {
    // Iron doors need more than a hand.
    if ((!is_door(s) && !is_trapdoor(s) && !is_gate(s)) || s.name.starts_with("iron_")) {
        return std::nullopt;
    }
    set(s, "open", s.get("open") == "true" ? "false" : "true");
    return s;
}

std::optional<BlockState> doubled(BlockState s) {
    if (!s.ends_with("_slab") || s.get("type") == "double") {
        return std::nullopt;
    }
    set(s, "type", "double");
    set_if_there(s, "waterlogged", "false");
    return s;
}
std::optional<BlockState> rehung(BlockState s) {
    if (!is_door(s)) {
        return std::nullopt;
    }
    set(s, "hinge", s.get("hinge") == "right" ? "left" : "right");
    return s;
}

struct Half {
    Int3 step;
    BlockState state;
};
std::optional<Half> other_half(BlockState s) {
    if (is_door(s) || is_one_of(s.name, {"tall_grass", "large_fern", "sunflower", "lilac", "rose_bush", "peony", "tall_seagrass", "pitcher_plant"})) {
        const bool low = s.get("half", "lower") == "lower";
        set(s, "half", low ? "upper" : "lower");
        return Half{{0, low ? 1 : -1, 0}, s};
    }
    if (is_bed(s)) {
        const bool foot = s.get("part", "foot") == "foot";
        const Int3 ahead = engine::step_of(engine::kQuarters[quarter_of(s.get("facing"))]);
        set(s, "part", foot ? "head" : "foot");
        return Half{foot ? ahead : ahead * -1, s};
    }
    return std::nullopt;
}

template <typename Take>  // Take(Placing, optional<BlockState>)
void each_placing(const BlockState& held, Take take) {
    for (const Side side : engine::kSides) {
        for (std::size_t quarter = 0; quarter < 4; ++quarter) {
            for (const bool upper : {false, true}) {
                const Placing placing{side, quarter, upper};
                take(placing, put_form(held, placing));
            }
        }
    }
}

bool is_wet(std::string_view name) { return is_one_of(name, {"water", "lava", "bubble_column"}); }
bool gives_way(const BlockState& s) {
    return is_wet(s.name) || is_one_of(s.name, {"air", "cave_air", "void_air", "short_grass", "tall_grass", "fern", "large_fern", "dead_bush", "seagrass", "tall_seagrass", "fire", "vine", "leaf_litter"}) ||
           (s.name == "snow" && s.get("layers", "1") == "1");
}
bool stays(const BlockState& s) {
    return is_wet(s.name) || is_one_of(s.name, {"air", "cave_air", "void_air", "bedrock", "barrier", "light", "end_portal_frame", "structure_void"});
}

class Numbers {
public:
    explicit Numbers(std::span<const std::string> names) {
        numbers_.reserve(names.size());
        for (std::size_t id = 0; id < names.size(); ++id) {
            numbers_.emplace(names[id], static_cast<CellId>(id));
        }
    }
    CellId of(const BlockState& state) const {
        const auto found = numbers_.find(text_of(state));
        return found == numbers_.end() ? engine::kUnknown : found->second;
    }

private:
    std::unordered_map<std::string_view, CellId> numbers_;
};

}  // namespace

std::vector<std::string> forms_of(const std::string& name) { return forms_of(std::span(&name, 1)); }

std::vector<std::string> forms_of(std::span<const std::string> names) {
    std::vector<std::string> all(names.begin(), names.end());
    std::unordered_set<std::string> known(names.begin(), names.end());
    // Each new form is asked again, until nothing new comes. All names in one list: a world holds a hundred forms of the same
    // wall, and each of them leads to all the others.
    const auto add = [&](const BlockState& state) {
        if (std::string text = text_of(state); known.insert(text).second) {
            all.push_back(std::move(text));
        }
    };
    for (std::size_t i = 0; i < all.size(); ++i) {
        const BlockState state(all[i]);
        const BlockState held = held_form(state);
        if (!stays(state)) {
            add(held);
        }
        if (all[i] == text_of(held)) {
            each_placing(held, [&](const Placing&, const std::optional<BlockState>& put) {
                if (put) {
                    add(*put);
                }
            });
        }
        each_joined(state, add);
        if (const auto used = clicked(state)) {
            add(*used);
        }
        if (const auto half = other_half(state)) {
            add(half->state);
        }
        if (const auto full = doubled(state)) {
            add(*full);
        }
        if (const auto turned = rehung(state)) {
            add(*turned);
        }
    }
    return all;
}

engine::HandTable hands_of(std::span<const std::string> names) {
    const Numbers numbers(names);
    engine::HandTable table;
    table.kinds.reserve(names.size());
    std::map<std::array<CellId, engine::kPlacings>, std::uint32_t> known;
    for (std::size_t id = 0; id < names.size(); ++id) {
        const BlockState state(names[id]);
        HandKind& kind = table.kinds.emplace_back();
        kind.stays = stays(state);
        kind.gives_way = gives_way(state);
        if (const auto side = rests_on(names[id])) {
            kind.rests = true;
            kind.rests_on = *side;
        }
        if (const auto used = clicked(state)) {
            kind.used = numbers.of(*used);
        }
        if (const auto half = other_half(state)) {
            kind.other_id = numbers.of(half->state);
            kind.other = kind.other_id == engine::kUnknown ? Int3{} : half->step;
        }
        if (const auto full = doubled(state)) {
            kind.doubled = numbers.of(*full);
            kind.open_side = state.get("type") == "top" ? Side::down : Side::up;
        }
        if (const auto turned = rehung(state)) {
            kind.rehung = numbers.of(*turned);
            kind.hangs_right = state.get("hinge") == "right";
            kind.quarter = static_cast<std::uint8_t>(quarter_of(state.get("facing")));
        }
        if (kind.stays) {
            continue;
        }
        const BlockState held = held_form(state);
        kind.held = numbers.of(held);
        if (kind.held != id) {
            continue;
        }
        std::array<CellId, engine::kPlacings> forms{};
        each_placing(held, [&](const Placing& placing, const std::optional<BlockState>& put) { forms[index_of(placing)] = put ? numbers.of(*put) : engine::kUnknown; });
        if (std::ranges::any_of(forms, [&](CellId form) { return form != id; })) {
            const auto [entry, is_new] = known.try_emplace(forms, static_cast<std::uint32_t>(table.forms.size()));
            if (is_new) {
                table.forms.push_back(forms);
            }
            kind.forms = entry->second;
        }
    }
    table.check();
    return table;
}

std::span<const std::string> first_row() {
    static const std::vector<std::string> kRow = [] {
        std::vector<std::string> row;
        for (const char* const state : {"stone_bricks", "oak_planks", "glass", "oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false]", "oak_slab[type=bottom,waterlogged=false]", "oak_door[facing=north,half=lower,hinge=left,open=false,powered=false]", "oak_fence[waterlogged=false]", "ladder[facing=north,waterlogged=false]", "torch"}) {
            row.push_back(text_of(held_form(BlockState(state))));
        }
        return row;
    }();
    return kRow;
}

std::string_view creature_look() { return "minecraft:orange_concrete"; }

std::string label_of(std::string_view name) {
    std::string text = BlockState(name).name;
    std::ranges::replace(text, '_', ' ');
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

std::optional<Side> rests_on(std::string_view name) {
    const BlockState s(name);
    const auto behind = [&] { return opposite(engine::kQuarters[quarter_of(s.get("facing"))]); };
    if (is_wall_sign(s) || is_wall_torch(s) || s.name == "ladder" || s.ends_with("_wall_banner")) {
        return behind();
    }
    if (s.ends_with("_button") || s.name == "lever") {
        return s.get("face") == "wall" ? behind() : s.get("face") == "ceiling" ? Side::up : Side::down;
    }
    if (is_door(s) || is_one_of(s.name, {"tall_grass", "large_fern", "sunflower", "lilac", "rose_bush", "peony"})) {
        return s.get("half") == "upper" ? std::nullopt : std::optional(Side::down);  // the upper half goes with the lower one
    }
    if (s.ends_with("lantern") && !s.ends_with("jack_o_lantern") && !s.ends_with("sea_lantern")) {
        return s.get("hanging") == "true" ? Side::up : Side::down;
    }
    if (is_torch(s) || is_standing_sign(s) || s.name.starts_with("potted_") ||
        ends_with_any(s.name, {"_carpet", "_pressure_plate", "rail", "_sapling", "_tulip", "_banner", "candle"}) ||
        is_one_of(s.name, {"short_grass", "fern", "dead_bush", "bush", "firefly_bush", "dandelion", "poppy", "azure_bluet", "oxeye_daisy", "cornflower", "allium", "lily_of_the_valley", "blue_orchid",
                           "torchflower", "wither_rose", "wheat", "carrots", "potatoes", "beetroots", "brown_mushroom", "red_mushroom", "flower_pot", "snow", "cake", "redstone_wire", "pink_petals",
                           "wildflowers", "leaf_litter"})) {
        return Side::down;
    }
    return std::nullopt;
}

Joins::Joins(std::span<const std::string> names) {
    const Numbers numbers(names);
    std::unordered_map<std::string, std::uint32_t> families;
    infos_.reserve(names.size());
    for (const std::string& name : names) {
        const BlockState s(name);
        Info& info = infos_.emplace_back();
        info.facing = static_cast<std::uint8_t>(quarter_of(s.get("facing")));
        info.top = s.get("half") == "top";
        info.wooden = s.name != "nether_brick_fence";
        info.kind = is_stairs(s) ? Kind::stairs : is_gate(s) ? Kind::gate : is_fence(s) ? Kind::fence : is_wall(s) ? Kind::wall : is_pane(s) ? Kind::pane : is_sturdy(name) ? Kind::sturdy : Kind::other;
        std::vector<CellId> forms;
        std::string first;
        each_joined(s, [&](const BlockState& form) {
            first = first.empty() ? text_of(form) : first;
            forms.push_back(numbers.of(form));
        });
        if (!forms.empty()) {
            const auto [entry, is_new] = families.try_emplace(first, static_cast<std::uint32_t>(forms_.size()));
            if (is_new) {
                forms_.insert(forms_.end(), forms.begin(), forms.end());
            }
            info.family = entry->second;
        }
    }
}

CellId Joins::joined(Int3 cell, const std::function<CellId(Int3)>& at) const {
    const CellId id = at(cell);
    if (id >= infos_.size()) {
        return id;
    }
    const Info& me = infos_[id];
    if (me.kind == Kind::other || me.kind == Kind::sturdy || me.kind == Kind::gate) {
        return id;
    }
    std::array<Info, 4> beside;
    for (std::size_t quarter = 0; quarter < 4; ++quarter) {
        const CellId there = at(cell + engine::step_of(engine::kQuarters[quarter]));
        if (there >= infos_.size()) {
            return id;  // nobody knows what is there: better as it was
        }
        beside[quarter] = infos_[there];
    }
    std::size_t variant = 0;
    if (me.kind == Kind::stairs) {
        const auto matches = [&](std::size_t quarter) { return beside[quarter & 3].kind == Kind::stairs && beside[quarter & 3].top == me.top; };
        // A neighbour that faces the same way keeps the stair straight on that side.
        const auto is_free = [&](std::size_t quarter) { return !matches(quarter) || beside[quarter & 3].facing != me.facing; };
        const std::size_t ahead = me.facing, back = ahead + 2, left = (ahead + 3) & 3;
        const auto crosses = [&](std::size_t quarter) { return matches(quarter) && ((beside[quarter & 3].facing ^ me.facing) & 1) != 0; };
        if (crosses(ahead) && is_free(beside[ahead].facing + 2U)) {
            variant = beside[ahead].facing == left ? 1 : 2;
        } else if (crosses(back) && is_free(beside[back & 3].facing)) {
            variant = beside[back & 3].facing == left ? 3 : 4;
        }
    } else {
        for (std::size_t quarter = 0; quarter < 4; ++quarter) {
            const Info& other = beside[quarter];
            const bool joins = other.kind == Kind::sturdy ||
                               (other.kind == Kind::stairs && other.facing == ((quarter + 2) & 3)) ||  // only with its full back
                               (other.kind == Kind::gate && me.kind != Kind::pane && ((other.facing ^ quarter) & 1) != 0) ||
                               (me.kind == Kind::fence ? other.kind == Kind::fence && me.wooden == other.wooden : other.kind == Kind::wall || other.kind == Kind::pane);
            variant |= joins ? std::size_t{1} << quarter : 0;
        }
        if (me.kind == Kind::wall) {
            const CellId on_top = at(cell + Int3{0, 1, 0});
            const Kind above = on_top < infos_.size() ? infos_[on_top].kind : Kind::other;
            const bool straight = variant == 0b0101 || variant == 0b1010;
            const bool post = !straight || (on_top != engine::kEmpty && on_top != engine::kUnknown && above != Kind::sturdy);
            variant |= (above == Kind::sturdy || above == Kind::wall ? 16U : 0U) | (post ? 32U : 0U);
        }
    }
    const CellId form = forms_[me.family + variant];
    return form == engine::kUnknown ? id : form;
}

void Joins::join(Int3 changed, const std::function<CellId(Int3)>& at, std::vector<engine::Change>& more) const {
    for (const Int3 step : {Int3{0, 0, 0}, Int3{0, -1, 0}, Int3{0, 0, -1}, Int3{1, 0, 0}, Int3{0, 0, 1}, Int3{-1, 0, 0}}) {
        const Int3 cell = changed + step;
        if (const CellId now = at(cell), then = joined(cell, at); then != now) {
            more.push_back({.cell = cell, .after = then});
        }
    }
}

}  // namespace replica
