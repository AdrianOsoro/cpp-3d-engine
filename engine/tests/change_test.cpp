// Deeds against a slow simple world that is nothing but a map of cells; what follows from a change; undoing; and the same
// result on any number of threads.
#include "engine/change/changes.hpp"

#include <algorithm>
#include <map>
#include <print>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

enum : CellId { air, stone, door_low, door_high, torch, sand, endless };

// Six by four by six sections; those at the west side are not loaded, and over the top is air.
struct Land {
    Box3 box{{-3, -1, -3}, {6, 4, 6}};
    std::vector<PackedSection> sections = std::vector<PackedSection>(box.size());
    PackedSection sky;
    SectionSource source() {
        return [this](Int3 place) -> const PackedSection* {
            if (!box.contains({place.x, box.low.y, place.z}) || place.x == box.low.x || place.y < box.low.y) {
                return nullptr;
            }
            return box.contains(place) ? &sections[box.index(place)] : &sky;
        };
    }
    void take(const Outcome& outcome) {
        for (const NewSection& fresh : outcome.sections) {
            CHECK(box.contains(fresh.place));
            sections[box.index(fresh.place)] = fresh.cells;
        }
    }
    CellId at(Int3 cell) {
        const PackedSection* const section = source()(floor_div(cell, 32));
        return section == nullptr ? kUnknown : SectionReader(*section).at(cell_index(cell.x & 31, cell.y & 31, cell.z & 31));
    }
};

// A door is two halves, a torch needs stone to its west, sand without anything below falls apart, and `endless` spreads up
// for ever.
class Rules : public CellRules {
public:
    void follow(const Change& change, CellsNow& cells, std::vector<Change>& more) const override {
        const Int3 up = change.cell + Int3{0, 1, 0}, down = change.cell - Int3{0, 1, 0}, east = change.cell + Int3{1, 0, 0};
        if (change.before == door_low && change.after != door_low && cells.at(up) == door_high) {
            more.push_back({up, air});
        }
        if (change.before == door_high && change.after != door_high && cells.at(down) == door_low) {
            more.push_back({down, air});
        }
        if (change.after == door_low && cells.at(up) != door_high) {
            more.push_back({up, door_high, air});  // only where there is room
        }
        if (change.before == stone && cells.at(east) == torch) {
            more.push_back({east, air});
        }
        if (change.after == air && cells.at(up) == sand) {
            more.push_back({up, air});
        }
        if (change.after == endless) {
            more.push_back({up, endless});
        }
    }
};

const ChangeLimits kLimits{.top = 90, .most_followers = 40};

void test_rules() {
    Jobs jobs(2);
    Land land;
    const Rules rules;
    const auto act = [&](const Deed& deed) {
        const Outcome outcome = do_deeds(land.source(), &rules, {&deed, 1}, 7, kLimits, jobs);
        CHECK(outcome.ends.size() == 1 && outcome.done.empty() == outcome.sections.empty());
        land.take(outcome);
        return outcome;
    };
    // The lower half brings the upper one, in the next section; taking either takes both.
    const Int3 low{5, 31, 5}, high{5, 32, 5};
    Outcome outcome = act({{low, door_low}});
    CHECK(outcome.done.size() == 2 && outcome.done[0] == (Change{low, door_low, air, 7}) && outcome.done[1] == (Change{high, door_high, air, 7}) && outcome.sections.size() == 2);
    CHECK(outcome.sections[0].place == (Int3{0, 0, 0}) && outcome.sections[0].low == (Int3{5, 31, 5}) && outcome.sections[0].high == (Int3{5, 31, 5}));
    CHECK(land.at(low) == door_low && land.at(high) == door_high);
    const Outcome taken = act({{high, air, door_high}});
    CHECK(land.at(low) == air && land.at(high) == air && taken.done.size() == 2);
    // Undoing brings both back, and nothing more follows.
    outcome = act(undo_of(taken.done));
    CHECK(outcome.done.size() == 2 && land.at(low) == door_low && land.at(high) == door_high);

    // No room for the upper half: then no door at all.
    CHECK(!act({{{9, 5, 9}, stone}}).done.empty());
    outcome = act({{{9, 4, 9}, door_low}});
    CHECK(outcome.done.empty() && outcome.sections.empty() && land.at({9, 4, 9}) == air);

    // A tower of sand falls with what it stood on, a torch with its wall.
    Deed tower{{{1, 0, 1}, stone}, {{2, 0, 1}, torch}};
    for (int y = 1; y <= 30; ++y) {
        tower.push_back({{1, y, 1}, sand});
    }
    CHECK(act(tower).done.size() == 32);
    CHECK(act({{{1, 0, 1}, air, stone}}).done.size() == 32 && land.at({2, 0, 1}) == air && land.at({1, 30, 1}) == air);
    // Rules that never end are stopped, and nothing remains of them. So is a follower over the top.
    CHECK(act({{{0, 0, 0}, endless}}).done.empty() && land.at({0, 0, 0}) == air && land.at({0, 20, 0}) == air);
    CHECK(act({{{0, 88, 0}, endless}}).done.empty() && act({{{0, 88, 0}, stone}}).done.empty() == false);

    // Refused: not loaded, too low, too high, not what one saw, one of several wrong, an impossible number.
    const std::vector<Deed> wrong{{{{-70, 0, 0}, stone}}, {{{0, -33, 0}, stone}}, {{{0, 90, 0}, stone}}, {{{0, 88, 0}, air, torch}}, {{{3, 0, 0}, stone}, {{3, 1, 0}, stone, stone}}, {{{0, 0, 0}, kUnknown}}, {}};
    for (const Deed& deed : wrong) {
        CHECK(act(deed).done.empty());
    }
    CHECK(land.at({3, 0, 0}) == air);
    // What changes nothing is no deed, and there and back leaves no new section.
    CHECK(act({{{0, 88, 0}, stone}}).done.empty());
    const std::vector<Deed> there_and_back{{{{3, 0, 0}, stone}}, {{{3, 0, 0}, air}}};
    outcome = do_deeds(land.source(), &rules, there_and_back, 1, kLimits, jobs);
    CHECK(outcome.done.size() == 2 && outcome.deed(0).size() == 1 && outcome.deed(1).size() == 1 && outcome.sections.empty());
    // The first of two who take the same stone gets it.
    act({{{3, 0, 0}, stone}});
    const std::vector<Deed> two{{{{3, 0, 0}, air, stone}}, {{{3, 0, 0}, air, stone}}, {{{4, 0, 0}, torch}}};
    outcome = do_deeds(land.source(), &rules, two, 1, kLimits, jobs);
    CHECK(outcome.deed(0).size() == 1 && outcome.deed(1).empty() && outcome.deed(2).size() == 1 && outcome.ends.size() == 3);
}

void test_against_simple() {
    Jobs one(1), many(7);
    Dice dice;
    Land land, other;
    std::map<Int3, CellId> simple;  // only what is not air
    std::vector<std::vector<Change>> all;
    for (std::uint64_t step = 0; step < 60; ++step) {
        std::vector<Deed> deeds;
        for (std::uint32_t i = 0; i < 1 + dice.next(300); ++i) {
            Deed deed;
            const int wide = step % 3 == 0 ? 6 : 150;  // also many in the same few cells
            for (std::uint32_t j = 0; j < 1 + dice.next(3); ++j) {
                const auto place = [&](int from) { return from + static_cast<int>(dice.next(static_cast<std::uint32_t>(wide))); };
                deed.push_back({{place(-80), place(-20) % 64, place(-80)}, static_cast<CellId>(dice.next(6)), dice.next(3) == 0 ? static_cast<CellId>(dice.next(3)) : kUnknown});
            }
            deeds.push_back(deed);
        }
        const Outcome outcome = do_deeds(land.source(), nullptr, deeds, step, kLimits, one);
        const Outcome same = do_deeds(other.source(), nullptr, deeds, step, kLimits, many);
        CHECK(outcome.done == same.done && outcome.ends == same.ends && outcome.sections.size() == same.sections.size());
        for (std::size_t i = 0; i < outcome.sections.size(); ++i) {
            CHECK(outcome.sections[i].place == same.sections[i].place && outcome.sections[i].cells == same.sections[i].cells && (i == 0 || outcome.sections[i - 1].place < outcome.sections[i].place));
        }
        for (std::size_t i = 0; i < deeds.size(); ++i) {
            std::map<Int3, CellId> tried = simple;
            bool good = true;
            std::size_t changed = 0;
            for (const Change& change : deeds[i]) {
                const CellId now = tried.contains(change.cell) ? tried[change.cell] : CellId{air};
                good = good && change.cell.x >= -64 && change.cell.y >= -32 && change.cell.x < 96 && change.cell.z < 96 && (change.before == kUnknown || change.before == now);
                changed += now != change.after ? 1 : 0;
                tried[change.cell] = change.after;
            }
            CHECK(outcome.deed(i).size() == (good ? changed : 0));
            if (good) {
                simple = std::move(tried);
            }
            all.emplace_back(outcome.deed(i).begin(), outcome.deed(i).end());
        }
        land.take(outcome);
        other.take(same);
        for (const auto& [cell, id] : simple) {
            CHECK(land.at(cell) == id);
        }
    }
    // Everything undone, the last deed first: the land is as it was.
    std::vector<Deed> back;
    for (std::size_t i = all.size(); i-- > 0;) {
        if (!all[i].empty()) {
            back.push_back(undo_of(all[i]));
        }
    }
    const Outcome outcome = do_deeds(land.source(), nullptr, back, 100, kLimits, many);
    for (std::size_t i = 0; i < back.size(); ++i) {
        CHECK(outcome.deed(i).size() == back[i].size());
    }
    land.take(outcome);
    CHECK(land.sections == Land().sections);
}

}  // namespace

int main() {
    test_rules();
    test_against_simple();
    std::println("changes: all good");
}
