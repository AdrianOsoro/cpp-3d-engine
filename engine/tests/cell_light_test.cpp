// The light that spreads from cell to cell, against sums so simple that they are surely right: every cell looks at its neighbours, again
// and again, until nothing changes any more.
#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>
#include <print>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/voxel/cell_light.hpp"

using namespace engine;

namespace {

enum : CellId { air, rock, lamp, weak_lamp, slab, glass, kKinds };

LookTable all_looks() {
    std::vector<Look> looks(kKinds);
    looks[air].empty = true;
    looks[lamp].light = 14;
    looks[weak_lamp].light = 5;
    looks[weak_lamp].layer = Layer::see_through;
    looks[slab].boxes = {{{0, 0, 0}, {16, 8, 16}}};  // covers only its underside
    looks[glass].layer = Layer::see_through;
    return LookTable(looks);
}

constexpr std::array<Int3, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};

struct World {
    explicit World(Int3 sections) : light(all_looks(), sections) {}
    void put(Int3 at, const Cells& cells) {
        now[at] = cells;
        const PackedSection packed = PackedSection::pack(cells);
        light.put(at, &packed);
    }
    void change(Int3 cell, CellId id) {
        const Int3 s = floor_div(cell, kSectionEdge), in = cell - s * kSectionEdge;
        now.at(s)[cell_index(in.x, in.y, in.z)] = id;
        light.change(cell, id);
    }
    // How many cells have other levels than the simple sums give.
    int wrong() const {
        const Int3 low = light.low() * kSectionEdge, count = light.sections() * kSectionEdge;
        const auto at = [&](int x, int y, int z) { return static_cast<std::size_t>((y * count.z + z) * count.x + x); };
        std::vector<CellId> ids(at(count.x - 1, count.y - 1, count.z - 1) + 1, kUnknown);
        for (const auto& [s, cells] : now) {
            if (light.contains(s)) {
                const Int3 from = s * kSectionEdge - low;
                for (int i = 0; i < static_cast<int>(kSectionCells); ++i) {
                    ids[at(from.x + i % 32, from.y + i / 1024, from.z + i / 32 % 32)] = cells[static_cast<std::size_t>(i)];
                }
            }
        }
        std::vector<int> sky(ids.size()), glow(ids.size());
        const auto closed = [](CellId id, int side) { return id == rock || id == lamp || id == kUnknown || (id == slab && side == 3); };
        for (bool again = true; again;) {
            again = false;
            for (int y = count.y - 1; y >= 0; --y) {
                for (int z = 0; z < count.z; ++z) {
                    for (int x = 0; x < count.x; ++x) {
                        const std::size_t here = at(x, y, z);
                        int most_sky = y == count.y - 1 && !closed(ids[here], 2) ? 45 : 0, most_glow = ids[here] == lamp ? 14 * 3 : ids[here] == weak_lamp ? 5 * 3 : 0;
                        const auto id = [&](Int3 n) { return n.x < 0 || n.y < 0 || n.z < 0 || n.x >= count.x || n.y >= count.y || n.z >= count.z ? kUnknown : ids[at(n.x, n.y, n.z)]; };
                        const Int3 me{x, y, z};
                        // Whether light gets from the cell on that side of `to` into it. What glows lets its own out everywhere.
                        const auto enters = [&](Int3 to, int side, bool glows) { return !closed(id(to), side) && (glows || !closed(id(to + kSteps[static_cast<std::size_t>(side)]), side ^ 1)); };
                        for (int a = 0; a < 6; ++a) {
                            const Int3 n = me + kSteps[static_cast<std::size_t>(a)];
                            if (enters(me, a, false)) {
                                const std::size_t there = at(n.x, n.y, n.z);
                                most_sky = std::max(most_sky, a == 2 && sky[there] == 45 ? 45 : sky[there] - 3);
                            }
                            if (id(n) != kUnknown && enters(me, a, id(n) == lamp)) {
                                most_glow = std::max(most_glow, glow[at(n.x, n.y, n.z)] - 3);
                            }
                            for (int b = 0; b < 6; ++b) {
                                const Int3 far = n + kSteps[static_cast<std::size_t>(b)];
                                if (b / 2 == a / 2 || id(far) == kUnknown || !enters(me, a, false)) {
                                    continue;
                                }
                                if (enters(n, b, false)) {
                                    most_sky = std::max(most_sky, sky[at(far.x, far.y, far.z)] - 4);
                                }
                                if (enters(n, b, id(far) == lamp)) {
                                    most_glow = std::max(most_glow, glow[at(far.x, far.y, far.z)] - 4);
                                }
                            }
                        }
                        again |= most_sky != sky[here] || most_glow != glow[here];
                        sky[here] = most_sky;
                        glow[here] = most_glow;
                    }
                }
            }
        }
        int bad = 0;
        for (int y = 0; y < count.y; ++y) {
            for (int z = 0; z < count.z; ++z) {
                for (int x = 0; x < count.x; ++x) {
                    const Int3 cell = low + Int3{x, y, z};
                    bad += light.sky(cell) != sky[at(x, y, z)] || light.glow(cell) != glow[at(x, y, z)];
                }
            }
        }
        return bad;
    }
    CellLight light;
    std::map<Int3, Cells> now;
};

const Cells kAllAir{};

// A house of stone, 12 wide inside, whose door is one cell wide and two high.
void test_house() {
    World world({1, 1, 1});
    auto cells = std::make_unique<Cells>();
    for (int y = 0; y < 8; ++y) {
        for (int z = 8; z < 22; ++z) {
            for (int x = 8; x < 22; ++x) {
                const bool wall = y == 0 || y == 7 || z == 8 || z == 21 || x == 8 || x == 21;
                (*cells)[cell_index(x, y, z)] = wall ? rock : air;
            }
        }
    }
    world.put({0, 0, 0}, *cells);
    world.light.spread();
    CHECK(world.light.sky({3, 1, 3}) == 45 && world.light.sky({15, 1, 15}) == 0 && world.light.sky({15, 7, 15}) == 0);
    world.change({8, 1, 15}, air);
    world.change({8, 2, 15}, air);
    world.light.spread();
    // 3 less with each step in through the door, and 4 for each slantwise.
    CHECK(world.light.sky({8, 1, 15}) == 42 && world.light.sky({9, 1, 15}) == 39 && world.light.sky({20, 1, 15}) == 6 && world.light.sky({11, 1, 17}) == 31);
    CHECK(world.wrong() == 0);
    world.change({15, 6, 15}, lamp);
    world.light.spread();
    CHECK(world.light.glow({15, 6, 15}) == 42 && world.light.glow({15, 5, 15}) == 39 && world.light.glow({15, 7, 15}) == 0);  // solid itself, but it glows; the roof lets nothing through
    CHECK(world.wrong() == 0);
    world.change({15, 6, 15}, weak_lamp);
    world.light.spread();
    CHECK(world.light.glow({15, 5, 15}) == 12 && world.light.glow({13, 4, 15}) == 7 && world.light.glow({15, 1, 15}) == 0);
    world.change({15, 6, 15}, air);
    world.change({8, 1, 15}, rock);
    world.change({8, 2, 15}, rock);
    world.light.spread();
    int left = 0;
    for (int y = 1; y < 7; ++y) {
        for (int z = 9; z < 21; ++z) {
            for (int x = 9; x < 21; ++x) {
                left += world.light.sky({x, y, z}) + world.light.glow({x, y, z});
            }
        }
    }
    CHECK(left == 0);  // the lamp is out and the door is shut: nothing may stay behind
    CHECK(world.wrong() == 0);
}

Cells chance(Dice& dice, std::uint32_t filled_of_ten) {
    Cells cells{};
    for (CellId& cell : cells) {
        if (dice.next(10) < filled_of_ten) {
            const std::uint32_t kind = dice.next(100);
            cell = kind < 70 ? rock : kind < 85 ? slab : kind < 96 ? glass : kind < 98 ? weak_lamp : lamp;
        }
    }
    return cells;
}

void test_against_simple_sums() {
    Dice dice;
    World world({2, 2, 1});
    world.light.move({-1, 0, 3});
    for (int i = 0; i < 4; ++i) {
        world.put({-1 + i % 2, i / 2, 3}, chance(dice, i / 2 == 0 ? 6 : 3));
    }
    world.light.spread();
    CHECK(world.wrong() == 0);
    int bad = 0;
    for (int round = 0; round < 12; ++round) {
        for (int k = 0; k < 40; ++k) {
            world.change({static_cast<int>(dice.next(64)) - 32, static_cast<int>(dice.next(64)), 96 + static_cast<int>(dice.next(32))}, static_cast<CellId>(dice.next(kKinds)));
        }
        world.light.spread();
        bad += world.wrong();
    }
    CHECK(bad == 0);
    // Sections come and go.
    world.light.put({-1, 1, 3}, nullptr);
    world.now.erase({-1, 1, 3});
    world.light.spread();
    CHECK(world.wrong() == 0);
    // The box moves: what stays in it is lit as if nothing else had ever been there.
    CHECK(world.light.move({0, 0, 3}));
    CHECK(world.wrong() == 0);
    world.put({1, 0, 3}, chance(dice, 4));
    world.put({1, 1, 3}, kAllAir);
    world.light.spread();
    CHECK(world.wrong() == 0);
    CHECK(!world.light.move({0, 1, 3}));  // up: all has to be put in again
    world.put({0, 1, 3}, kAllAir);
    world.light.spread();
    CHECK(world.light.sky({5, 40, 100}) == 0);  // above it nothing is known
}

void test_changed() {
    World world({2, 1, 2});
    for (int i = 0; i < 4; ++i) {
        world.put({i % 2, 0, i / 2}, kAllAir);
    }
    world.light.spread();
    std::vector<Int3> changed;
    world.light.take_changed(changed);
    CHECK(changed.size() == 4);
    world.light.take_changed(changed);
    CHECK(changed.empty());
    world.change({16, 5, 16}, weak_lamp);
    world.light.spread();
    world.light.take_changed(changed);
    CHECK((changed == std::vector<Int3>{{0, 0, 0}}));
    world.change({30, 5, 16}, weak_lamp);  // near the border
    world.light.spread();
    world.light.take_changed(changed);
    CHECK((changed == std::vector<Int3>{{0, 0, 0}, {1, 0, 0}}));
}

// The size that a game needs: hills with holes in them, 256 cells wide and 128 high.
void measure() {
    CellLight light(all_looks(), {8, 4, 8});
    Dice dice;
    std::vector<PackedSection> packed;
    for (int i = 0; i < 256; ++i) {
        Cells cells{};
        for (int k = 0; k < static_cast<int>(kSectionCells); ++k) {
            const int x = i % 8 * 32 + k % 32, y = i / 64 * 32 + k / 1024, z = i / 8 % 8 * 32 + k / 32 % 32;
            const bool hole = (x / 6 + y / 6 + z / 6) % 3 == 0;
            cells[static_cast<std::size_t>(k)] = y < 50 + (x * 7 + z * 3) % 40 / 4 && !hole ? rock : air;
        }
        packed.push_back(PackedSection::pack(cells));
    }
    const Stopwatch all;
    for (int i = 0; i < 256; ++i) {
        light.put({i % 8, i / 64, i / 8 % 8}, &packed[static_cast<std::size_t>(i)]);
    }
    light.spread();
    const double whole = all.seconds();
    const Stopwatch edits;
    for (int i = 0; i < 200; ++i) {
        const Int3 at{20 + static_cast<int>(dice.next(200)), static_cast<int>(dice.next(70)), 20 + static_cast<int>(dice.next(200))};
        light.change(at, i % 2 == 0 ? lamp : rock);
        light.spread();
    }
    std::println("256 x 128 x 256 cells: {:.1f} ms from nothing, {:.3f} ms for a change", whole * 1000, edits.seconds() * 1000 / 200);
}

}  // namespace

int main() {
    test_house();
    test_against_simple_sums();
    test_changed();
    measure();
}
