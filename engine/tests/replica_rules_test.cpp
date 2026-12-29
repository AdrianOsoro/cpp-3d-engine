// What follows from a change in Minecraft's world, tried out on a small piece of land.
#include "engine/adapter/replica_rules.hpp"

#include <algorithm>
#include <ranges>
#include <print>
#include <set>

#include "engine/adapter/replica.hpp"
#include "engine/adapter/replica_play.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

constexpr std::string_view kSome[]{
    "air", "stone", "torch", "poppy", "short_grass", "ladder[facing=north,waterlogged=false]", "oak_door[facing=east,half=lower,hinge=left,open=false,powered=false]",
    "red_bed[facing=east,occupied=false,part=foot]", "oak_fence[east=false,north=false,south=false,waterlogged=false,west=false]", "tall_grass[half=lower]", "oak_wall_sign[facing=east,waterlogged=false]"};

struct Land {
    std::vector<std::string> names;
    std::shared_ptr<const CellRules> rules;
    PackedSection section;
    Jobs jobs{1};
    std::vector<Change> done;  // by the last deed

    Land() {
        for (const std::string_view some : kSome) {
            names.push_back("minecraft:" + std::string(some));
        }
        const std::vector<std::string> more = replica::forms_of_all(names);
        names.insert(names.end(), more.begin(), more.end());
        CHECK(replica::forms_of_all(names).empty());  // nothing leads out of the list
        rules = replica::rules_of(names);
    }
    CellId id(std::string_view state) const {
        const auto found = std::ranges::find(names, "minecraft:" + std::string(state));
        CHECK(found != names.end());
        return static_cast<CellId>(found - names.begin());
    }
    std::string_view at(Int3 cell) const { return std::string_view(names[SectionReader(section).at(cell_index(cell.x, cell.y, cell.z))]).substr(10); }
    bool act(const Deed& deed) {
        const Outcome outcome = do_deeds([this](Int3 place) { return place == Int3{} ? &section : nullptr; }, rules.get(), {&deed, 1}, 0, {}, jobs);
        done = outcome.done;
        if (!outcome.sections.empty()) {
            section = outcome.sections[0].cells;
        }
        return !done.empty();
    }
    bool put(Int3 cell, std::string_view state) { return act({{cell, id(state)}}); }
    bool take(Int3 cell) { return act({{cell, kEmpty}}); }
};

constexpr std::string_view kLower = "oak_door[facing=east,half=lower,hinge=left,open=false,powered=false]", kUpper = "oak_door[facing=east,half=upper,hinge=left,open=false,powered=false]";
constexpr std::string_view kLowerOpen = "oak_door[facing=east,half=lower,hinge=left,open=true,powered=false]", kUpperOpen = "oak_door[facing=east,half=upper,hinge=left,open=true,powered=false]";

// Asked together they become the same as each by itself.
void test_all_forms() {
    std::vector<std::string> names{"minecraft:cobblestone_wall[east=none,north=none,south=none,up=true,waterlogged=false,west=none]", "minecraft:cobblestone_wall[east=low,north=none,south=none,up=true,waterlogged=false,west=tall]",
                                   "minecraft:oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false]", "minecraft:oak_slab[type=top,waterlogged=true]"};
    for (const std::string_view some : kSome) {
        names.push_back("minecraft:" + std::string(some));
    }
    std::set<std::string> right;
    for (const std::string& name : names) {
        right.insert_range(replica::forms_of(name));
    }
    std::vector<std::string> all = names;
    all.append_range(replica::forms_of_all(names));
    CHECK(all.size() == right.size() && all.size() > names.size() + 100);  // none twice
    CHECK(std::set<std::string>(all.begin(), all.end()) == right);
}

void test_doors_and_beds() {
    Land land;
    const Int3 floor{5, 4, 5}, low{5, 5, 5}, high{5, 6, 5};
    CHECK(land.put(floor, "stone") && land.put(low, kLower) && land.at(high) == kUpper);
    // Opened by either half, and shut again.
    CHECK(land.put(high, kUpperOpen) && land.at(low) == kLowerOpen && land.done.size() == 2);
    CHECK(land.put(low, kLower) && land.at(high) == kUpper);
    // Taken by either half; undone, it is there again as a whole.
    for (const Int3 half : {low, high}) {
        CHECK(land.take(half) && land.at(low) == "air" && land.at(high) == "air" && land.done.size() == 2);
        CHECK(land.act(undo_of(land.done)) && land.at(low) == kLower && land.at(high) == kUpper && land.done.size() == 2);
    }
    // Without the floor it goes too, and comes back with it.
    CHECK(land.take(floor) && land.at(low) == "air" && land.at(high) == "air");
    CHECK(land.act(undo_of(land.done)) && land.at(floor) == "stone" && land.at(low) == kLower && land.at(high) == kUpper);
    // A lower half where the upper one was would stand on the old lower half, which goes with its partner: nothing is done.
    CHECK(!land.put(high, kLower) && land.at(low) == kLower && land.at(high) == kUpper && land.at(high + Int3{0, 1, 0}) == "air");
    // An upper half put down alone brings the lower one, which stands on the floor.
    CHECK(land.put({15, 3, 5}, "stone") && land.put({15, 5, 5}, "stone") && land.put({15, 6, 5}, kLower) && land.take({15, 5, 5}) && land.at({15, 6, 5}) == "air");
    CHECK(land.put({15, 5, 5}, kUpper) && land.at({15, 4, 5}) == kLower);
    // A bed's foot where its head was: the old foot goes, and the new bed lies one cell further on.
    const std::string_view foot = "red_bed[facing=east,occupied=false,part=foot]", head = "red_bed[facing=east,occupied=false,part=head]";
    CHECK(land.put({24, 5, 15}, foot) && land.put({25, 5, 15}, foot) && land.at({24, 5, 15}) == "air" && land.at({25, 5, 15}) == foot && land.at({26, 5, 15}) == head);
    CHECK(land.act(undo_of(land.done)) && land.at({24, 5, 15}) == foot && land.at({25, 5, 15}) == head && land.at({26, 5, 15}) == "air");
    // No room above: no door.
    CHECK(land.put({9, 7, 9}, "stone") && !land.put({9, 6, 9}, kLower) && land.at({9, 6, 9}) == "air");
    // Both halves put down in one deed, as hands do.
    CHECK(land.act({{{12, 5, 5}, land.id(kLower)}, {{12, 6, 5}, land.id(kUpper)}}) && land.done.size() == 2);

    CHECK(land.put({20, 5, 5}, "red_bed[facing=east,occupied=false,part=foot]") && land.at({21, 5, 5}) == "red_bed[facing=east,occupied=false,part=head]");
    CHECK(land.take({21, 5, 5}) && land.at({20, 5, 5}) == "air");
    CHECK(land.put({20, 5, 9}, "tall_grass[half=lower]") && land.at({20, 6, 9}) == "tall_grass[half=upper]" && land.take({20, 5, 9}) && land.at({20, 6, 9}) == "air");
}

void test_falling() {
    Land land;
    const Int3 wall{10, 10, 10};
    CHECK(land.put(wall, "stone") && land.put(wall + Int3{0, 1, 0}, "torch") && land.put(wall + Int3{0, 0, -1}, "ladder[facing=north,waterlogged=false]"));
    CHECK(land.put(wall + Int3{1, 0, 0}, "wall_torch[facing=east]") && land.put(wall + Int3{-1, 0, 0}, "wall_torch[facing=east]"));  // the last one hangs on nothing
    CHECK(land.put(wall, "stone") == false);
    CHECK(land.take(wall) && land.done.size() == 4);
    CHECK(land.at(wall + Int3{0, 1, 0}) == "air" && land.at(wall + Int3{0, 0, -1}) == "air" && land.at(wall + Int3{1, 0, 0}) == "air");
    CHECK(land.at(wall + Int3{-1, 0, 0}) == "wall_torch[facing=east]");  // it did not lean on this wall, so it stays
}

void test_fences() {
    Land land;
    const std::string_view alone = "oak_fence[east=false,north=false,south=false,waterlogged=false,west=false]", to_east = "oak_fence[east=true,north=false,south=false,waterlogged=false,west=false]";
    CHECK(land.put({5, 5, 5}, alone) && land.put({6, 5, 5}, alone) && land.at({5, 5, 5}) == to_east && land.done.size() == 3);
    CHECK(land.act(undo_of(land.done)) && land.at({5, 5, 5}) == alone && land.at({6, 5, 5}) == "air");
    CHECK(land.put({6, 5, 5}, "stone") && land.at({5, 5, 5}) == to_east && land.take({6, 5, 5}) && land.at({5, 5, 5}) == alone);
}

// Whatever is put down and taken away in whatever order: no half of anything is left alone, and undoing everything leads back.
void test_at_random() {
    Land land;
    Dice dice;
    std::vector<Feel> feels = replica::feels_of(land.names);
    feels[kEmpty] = Feel::passable;
    std::vector<Deed> back;
    for (int i = 0; i < 8000; ++i) {  // about one in three can be done; the others lack a floor or room
        const Int3 cell{static_cast<int>(4 + dice.next(6)), static_cast<int>(4 + dice.next(5)), static_cast<int>(4 + dice.next(6))};
        const std::uint32_t what = dice.next(static_cast<std::uint32_t>(land.names.size()) * 2);
        const CellId id = what < land.names.size() ? static_cast<CellId>(what) : CellId{kEmpty};
        // As hands do it: nothing is hung into the air. (Undoing the stone below a torch that hung there before would take it too.)
        // An upper half brings the lower one, which needs a floor as well.
        const auto side = replica::rests_on(land.names[id]);
        const Int3 below = land.names[id].contains("half=upper") ? cell - Int3{0, 2, 0} : cell + (side ? step_of(*side) : Int3{});
        if (below != cell && feels[land.id(land.at(below))] != Feel::solid) {
            continue;
        }
        if (land.act({{cell, id}})) {
            back.push_back(undo_of(land.done));
        }
        for (int x = 3; x < 11; ++x) {
            for (int y = 3; y < 10; ++y) {
                for (int z = 3; z < 11; ++z) {
                    const std::string_view here = land.at({x, y, z});
                    CHECK(!here.starts_with("oak_door") || !here.contains("half=lower") || (land.at({x, y + 1, z}).starts_with("oak_door") && land.at({x, y + 1, z}).contains("half=upper")));
                    CHECK(!here.starts_with("oak_door") || !here.contains("half=upper") || (land.at({x, y - 1, z}).starts_with("oak_door") && land.at({x, y - 1, z}).contains("half=lower")));
                }
            }
        }
    }
    CHECK(back.size() > 2000);
    for (const Deed& deed : std::views::reverse(back)) {
        CHECK(land.act(deed) && land.done.size() == deed.size());  // exactly this, nothing more follows
    }
    CHECK(land.section == PackedSection());
}

}  // namespace

int main() {
    test_all_forms();
    test_doors_and_beds();
    test_falling();
    test_fences();
    test_at_random();
    std::println("rules: all good");
}
