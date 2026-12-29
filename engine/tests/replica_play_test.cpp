// The blocks of the replica under a player's hands. The joining of fences and stairs is held against the generator's own.
#include "engine/adapter/replica_play.hpp"

#include <algorithm>
#include <map>
#include <set>

#include "core/connect.hpp"
#include "core/world.hpp"
#include "engine/hands/hands.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

constexpr std::string_view kSome[]{
    "air", "stone", "bedrock", "water[level=0]", "short_grass", "poppy", "torch", "glass", "ladder[facing=north,waterlogged=false]", "oak_log[axis=y]", "oak_slab[type=bottom,waterlogged=false]",
    "oak_door[facing=east,half=lower,hinge=left,open=false,powered=false]", "iron_door[facing=east,half=lower,hinge=left,open=false,powered=false]",
    "oak_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]", "oak_fence_gate[facing=north,in_wall=false,open=false,powered=false]",
    "oak_stairs[facing=west,half=bottom,shape=inner_left,waterlogged=false]", "stone_brick_stairs[facing=north,half=top,shape=straight,waterlogged=false]",
    "oak_fence[east=true,north=false,south=false,waterlogged=false,west=false]", "nether_brick_fence[east=false,north=false,south=false,waterlogged=false,west=false]",
    "glass_pane[east=false,north=false,south=false,waterlogged=false,west=false]", "iron_bars[east=false,north=false,south=false,waterlogged=false,west=false]",
    "andesite_wall[east=none,north=none,south=none,up=true,waterlogged=false,west=none]", "red_bed[facing=east,occupied=false,part=head]", "oak_wall_sign[facing=east,waterlogged=false]",
    "polished_blackstone_button[face=wall,facing=east,powered=false]", "smoker[facing=east,lit=false]", "oak_leaves[distance=3,persistent=true,waterlogged=false]"};

std::vector<std::string> list_of_names() {
    std::vector<std::string> names;
    std::set<std::string> seen;
    for (const std::string_view some : kSome) {
        for (std::string& form : replica::forms_of("minecraft:" + std::string(some))) {
            if (seen.insert(form).second) {
                names.push_back(std::move(form));
            }
        }
    }
    return names;
}

struct Blocks {
    CellId id(std::string_view state) const {
        const auto found = std::ranges::find(names, "minecraft:" + std::string(state));
        CHECK(found != names.end());
        return static_cast<CellId>(found - names.begin());
    }
    std::string_view put(std::string_view held, Placing placing) const {
        const HandKind& kind = table.kind(id(held));
        const CellId form = kind.forms == HandKind::kNone ? id(held) : table.forms[kind.forms][index_of(placing)];
        return form == kUnknown ? "nowhere" : std::string_view(names[form]).substr(10);
    }
    std::string_view name(CellId of) const { return of == kUnknown ? "nothing" : std::string_view(names[of]).substr(10); }

    std::vector<std::string> names = list_of_names();
    HandTable table = replica::hands_of(names);
};

void forms_are_complete() {
    // Whatever a form can become is in the list already, so no frame ever waits for a new name.
    const Blocks b;
    const std::set<std::string> all(b.names.begin(), b.names.end());
    CHECK(all.size() == b.names.size() && b.names[0] == "minecraft:air");
    for (const std::string& name : b.names) {
        for (const std::string& form : replica::forms_of(name)) {
            CHECK(all.contains(form));
        }
    }
    CHECK(replica::forms_of("minecraft:stone").size() == 1 && replica::forms_of("minecraft:air").size() == 1);
}

void put_down_as_in_the_game() {
    const Blocks b;
    const std::string_view stairs = "oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false]", slab = "oak_slab[type=bottom,waterlogged=false]";
    CHECK(b.put(stairs, {Side::up, 1, false}) == "oak_stairs[facing=east,half=bottom,shape=straight,waterlogged=false]");
    CHECK(b.put(stairs, {Side::west, 2, true}) == "oak_stairs[facing=south,half=top,shape=straight,waterlogged=false]");
    CHECK(b.put(slab, {Side::north, 0, true}) == "oak_slab[type=top,waterlogged=false]" && b.put(slab, {Side::up, 0, false}) == slab);
    CHECK(b.put("oak_log[axis=y]", {Side::west, 0, false}) == "oak_log[axis=x]");
    CHECK(b.put("torch", {Side::up, 0, false}) == "torch" && b.put("torch", {Side::east, 0, false}) == "wall_torch[facing=east]" && b.put("torch", {Side::down, 0, true}) == "nowhere");
    CHECK(b.put("ladder[facing=north,waterlogged=false]", {Side::south, 0, false}) == "ladder[facing=south,waterlogged=false]");
    CHECK(b.put("oak_sign[rotation=0,waterlogged=false]", {Side::up, 0, false}) == "oak_sign[rotation=0,waterlogged=false]");  // faces south, to whoever looks north
    CHECK(b.put("oak_sign[rotation=0,waterlogged=false]", {Side::up, 1, false}) == "oak_sign[rotation=4,waterlogged=false]");  // and west
    CHECK(b.put("smoker[facing=north,lit=false]", {Side::up, 0, false}) == "smoker[facing=south,lit=false]");  // its mouth towards the player
    CHECK(b.put("polished_blackstone_button[face=floor,facing=north,powered=false]", {Side::west, 1, false}) == "polished_blackstone_button[face=wall,facing=west,powered=false]");
}

void picked_in_one_form() {
    const Blocks b;
    const auto held = [&](std::string_view state) { return b.name(b.table.kind(b.id(state)).held); };
    CHECK(held("oak_stairs[facing=west,half=top,shape=inner_left,waterlogged=false]") == "oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false]");
    CHECK(held("oak_door[facing=east,half=upper,hinge=left,open=true,powered=false]") == "oak_door[facing=north,half=lower,hinge=left,open=false,powered=false]");
    CHECK(held("wall_torch[facing=west]") == "torch" && held("oak_wall_sign[facing=east,waterlogged=false]") == "oak_sign[rotation=0,waterlogged=false]");
    CHECK(held("oak_leaves[distance=3,persistent=true,waterlogged=false]") == "oak_leaves[distance=1,persistent=true,waterlogged=false]");
    CHECK(held("air") == "nothing" && held("water[level=0]") == "nothing");
}

void opened_and_shut() {
    const Blocks b;
    const auto used = [&](std::string_view state) { return b.name(b.table.kind(b.id(state)).used); };
    const std::string_view low = "oak_door[facing=east,half=lower,hinge=left,open=false,powered=false]", open = "oak_door[facing=east,half=lower,hinge=left,open=true,powered=false]";
    CHECK(used(low) == open && used(open) == low);
    CHECK(used("iron_door[facing=east,half=lower,hinge=left,open=false,powered=false]") == "nothing" && used("stone") == "nothing");
    CHECK(used("oak_fence_gate[facing=west,in_wall=false,open=false,powered=false]") == "oak_fence_gate[facing=west,in_wall=false,open=true,powered=false]");
    CHECK(used("oak_trapdoor[facing=west,half=top,open=true,powered=false,waterlogged=false]") == "oak_trapdoor[facing=west,half=top,open=false,powered=false,waterlogged=false]");
    const HandKind& door = b.table.kind(b.id(low));
    CHECK(door.other == (Int3{0, 1, 0}) && b.name(door.other_id) == "oak_door[facing=east,half=upper,hinge=left,open=false,powered=false]");
    const HandKind& head = b.table.kind(b.id("red_bed[facing=east,occupied=false,part=head]"));
    CHECK(head.other == (Int3{-1, 0, 0}) && b.name(head.other_id) == "red_bed[facing=east,occupied=false,part=foot]");
}

void doubles_and_hinges() {
    const Blocks b;
    const HandKind& top = b.table.kind(b.id("oak_slab[type=top,waterlogged=false]"));
    CHECK(b.name(top.doubled) == "oak_slab[type=double,waterlogged=false]" && top.open_side == Side::down);
    const HandKind& both = b.table.kind(b.id("oak_slab[type=double,waterlogged=false]"));
    CHECK(both.doubled == kUnknown && b.name(both.held) == "oak_slab[type=bottom,waterlogged=false]");
    CHECK(b.table.kind(b.id("stone")).doubled == kUnknown && b.table.kind(b.id("stone")).rehung == kUnknown);
    const HandKind& door = b.table.kind(b.id("oak_door[facing=east,half=upper,hinge=right,open=true,powered=false]"));
    CHECK(b.name(door.rehung) == "oak_door[facing=east,half=upper,hinge=left,open=true,powered=false]" && door.hangs_right && door.quarter == 1);
}

void stands_and_hangs() {
    using replica::rests_on;
    CHECK(rests_on("minecraft:poppy") == Side::down && rests_on("minecraft:ladder[facing=east]") == Side::west && !rests_on("minecraft:stone") && !rests_on("minecraft:grass_block[snowy=false]"));
    CHECK(rests_on("minecraft:lantern[hanging=true]") == Side::up && !rests_on("minecraft:sea_lantern") && rests_on("minecraft:stone_button[face=wall,facing=north]") == Side::south);
    const Blocks b;
    CHECK(b.table.kind(b.id("bedrock")).stays && !b.table.kind(b.id("stone")).stays && b.table.kind(b.id("short_grass")).gives_way && !b.table.kind(b.id("poppy")).gives_way);
    CHECK(replica::label_of("minecraft:oak_stairs[facing=north]") == "Oak stairs" && replica::label_of("minecraft:stone") == "Stone");
}

void the_first_row_can_be_held() {
    const auto row = replica::first_row();
    CHECK(row.size() == kRow);
    std::vector<std::string> names{"minecraft:air"};
    for (const std::string& name : row) {
        for (std::string& form : replica::forms_of(name)) {
            CHECK(std::ranges::find(names, form) == names.end());
            names.push_back(std::move(form));
        }
    }
    const HandTable table = replica::hands_of(names);
    for (const std::string& name : row) {
        const auto id = static_cast<CellId>(std::ranges::find(names, name) - names.begin());
        CHECK(table.kind(id).held == id);
    }
}

// Puts blocks down and takes them away one by one, joins after each, and compares with joining the finished land at once.
void joins_like_the_generator() {
    const Blocks b;
    const replica::Joins joins(b.names);
    constexpr int kWide = 7, kHigh = 4;
    const Int3 low{100, 0, 100};
    std::vector<CellId> kinds;
    for (std::size_t id = 0; id < b.names.size(); ++id) {
        const std::string_view name = b.name(static_cast<CellId>(id));
        const bool plain = b.table.kinds[id].held == id || (name.contains("_stairs") && name.contains("straight")) || name.contains("_gate");
        if (plain && (name.contains("stairs") || name.contains("fence") || name.contains("pane") || name.contains("bars") || name.contains("wall[") || name == "stone")) {
            kinds.push_back(static_cast<CellId>(id));
        }
    }
    CHECK(kinds.size() == 30);  // 16 stairs, 8 gates, 2 fences, 2 panes, a wall and stone
    Dice dice;
    std::size_t joined = 0;
    for (int round = 0; round < 12; ++round) {
        std::map<Int3, CellId> land;
        const auto at = [&](Int3 cell) {
            const auto found = land.find(cell);
            return found == land.end() ? kEmpty : found->second;
        };
        for (int i = 0; i < 400; ++i) {
            const Int3 cell = low + Int3{static_cast<int>(dice.next(kWide)), static_cast<int>(dice.next(kHigh)), static_cast<int>(dice.next(kWide))};
            land[cell] = dice.next(4) == 0 ? kEmpty : kinds[dice.next(static_cast<std::uint32_t>(kinds.size()))];
            std::vector<Change> todo;
            joins.join(cell, at, todo);
            for (std::size_t next = 0; next < todo.size(); ++next) {
                CHECK(todo.size() < 200);
                land[todo[next].cell] = todo[next].after;
                std::vector<Change> more;
                joins.join(todo[next].cell, at, more);
                todo.insert(todo.end(), more.begin(), more.end());
                ++joined;
            }
        }
        World world(0, 0, 0, 16);
        for (const auto& [cell, id] : land) {
            world.set(cell.x, cell.y, cell.z, world.id(b.name(id)));
        }
        connect_blocks(world);
        for (const auto& [cell, id] : land) {
            CHECK(world.state(world.get(cell.x, cell.y, cell.z)) == b.names[id]);
        }
    }
    CHECK(joined > 1000);
    // Beside land that is not loaded everything stays as it is.
    std::vector<Change> more;
    const CellId fence = b.id("oak_fence[east=true,north=false,south=false,waterlogged=false,west=false]");
    joins.join({0, 0, 0}, [&](Int3 cell) { return cell == Int3{} ? fence : kUnknown; }, more);
    CHECK(more.empty());
}

}  // namespace

int main() {
    forms_are_complete();
    put_down_as_in_the_game();
    picked_in_one_form();
    opened_and_shut();
    doubles_and_hinges();
    stands_and_hangs();
    the_first_row_can_be_held();
    joins_like_the_generator();
}
