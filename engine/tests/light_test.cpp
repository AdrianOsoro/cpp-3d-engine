// Light against the simple slow way: one large plain array of cells, gone through again and again until nothing changes.
#include "engine/voxel/light.hpp"

#include <algorithm>
#include <memory>
#include <print>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

enum : CellId { nothing, stone, glass, leaves, water, slab, stairs, pane, door, torch, bright_stone, kinds };

std::vector<Look> sample_looks() {
    std::vector<Look> looks(kinds);
    for (std::size_t id = 0; id < looks.size(); ++id) {
        looks[id].body = static_cast<std::uint16_t>(id);
    }
    looks[nothing].empty = true;
    looks[glass].layer = looks[pane].layer = looks[water].layer = Layer::see_through;
    looks[leaves].layer = Layer::cut_out;
    looks[leaves].dims = 1;
    looks[water].dims = 2;
    looks[water].boxes = {{{0, 0, 0}, {16, 14, 16}}};
    looks[water].fills_under_itself = true;
    looks[slab].boxes = {{{0, 0, 0}, {16, 8, 16}}};
    looks[stairs].boxes = {{{0, 0, 0}, {16, 8, 16}}, {{0, 8, 0}, {16, 16, 8}}};
    looks[pane].boxes = {{{0, 0, 7}, {16, 16, 9}}};
    looks[door].boxes = {{{0, 0, 13}, {16, 16, 16}}};
    looks[torch].boxes = {{{7, 0, 7}, {9, 10, 9}}};
    looks[torch].lamp = 12;
    looks[bright_stone].lamp = 15;
    return looks;
}

struct World {
    Box3 box;
    std::vector<Cells> cells;
    std::vector<PackedSection> packed;
    explicit World(Box3 b) : box(b), cells(b.size()) {}
    CellId& at(Int3 p) { return cells[box.index(floor_div(p, 32))][cell_index(p.x & 31, p.y & 31, p.z & 31)]; }
    Int3 low() const { return box.low * 32; }
    Int3 high() const { return (box.low + box.count) * 32; }
    int top() const { return box.low.y + box.count.y; }
    void pack() {
        packed.clear();
        for (const Cells& section : cells) {
            packed.push_back(PackedSection::pack(section));
        }
    }
    // What lies above is sky, everything else beyond is unknown, and so is what `known` leaves out.
    SectionAt sections(Box3 known) const {
        return [this, known](Int3 p) -> const PackedSection& {
            static const PackedSection sky(kEmpty), unknown(kUnknown);
            return p.y >= top() ? sky : box.contains(p) && known.contains(p) ? packed[box.index(p)] : unknown;
        };
    }
};

constexpr std::array<Int3, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};

// Shapes stated once more by hand, so that a mistake in the LookTable shows too.
bool blocked(CellId id, std::size_t side) {
    switch (id) {
        case stone: case bright_stone: case kUnknown: return true;
        case slab: return side == index_of(Side::down);
        case stairs: return side == index_of(Side::down) || side == index_of(Side::north);
        case door: return side == index_of(Side::south);
        default: return false;
    }
}
bool stopped(CellId id, int axis) {
    switch (id) {
        case stone: case bright_stone: case glass: case kUnknown: return true;
        case slab: return axis == 1;
        case stairs: return axis != 0;
        case pane: case door: return axis == 2;
        default: return false;
    }
}
int dims(CellId id) { return id == leaves ? 1 : id == water ? 2 : 0; }
bool dark(CellId id) { return id == stone || id == kUnknown || id == bright_stone; }

struct Slow {
    Int3 low, size;
    std::vector<int> sky, lamp;
    std::vector<char> outside;
    std::size_t at(Int3 p) const { return static_cast<std::size_t>(((p.y - low.y) * size.z + p.z - low.z) * size.x + p.x - low.x); }
};

Slow slow(World& world) {
    Slow out{world.low(), world.high() - world.low(), {}, {}, {}};
    const auto count = static_cast<std::size_t>(out.size.x) * static_cast<std::size_t>(out.size.y) * static_cast<std::size_t>(out.size.z);
    out.sky.assign(count, 0);
    out.lamp.assign(count, 0);
    out.outside.assign(count, 0);
    const auto inside = [&](Int3 p) { return p.x >= world.low().x && p.y >= world.low().y && p.z >= world.low().z && p.x < world.high().x && p.y < world.high().y && p.z < world.high().z; };
    std::vector<Int3> all;
    for (int y = world.high().y - 1; y >= world.low().y; --y) {
        for (int z = world.low().z; z < world.high().z; ++z) {
            for (int x = world.low().x; x < world.high().x; ++x) {
                const Int3 p{x, y, z}, above{x, y + 1, z};
                all.push_back(p);
                const CellId id = world.at(p);
                const bool lit_above = !inside(above) || (out.sky[out.at(above)] == 15 && !blocked(world.at(above), index_of(Side::down)));
                if (lit_above && !blocked(id, index_of(Side::up)) && dims(id) == 0) {
                    out.sky[out.at(p)] = 15;
                    out.outside[out.at(p)] = 1;
                }
                out.lamp[out.at(p)] = id == torch ? 12 : id == bright_stone ? 15 : 0;
            }
        }
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (const Int3 p : all) {
            for (std::size_t side = 0; side < 6; ++side) {
                const Int3 q = p + kSteps[side];
                if (!inside(q)) {
                    continue;
                }
                const CellId from = world.at(p), to = world.at(q);
                const std::size_t a = out.at(p), b = out.at(q);
                if (!blocked(to, side ^ 1)) {
                    if (!blocked(from, side) && out.sky[a] - 1 - dims(to) > out.sky[b]) {
                        out.sky[b] = out.sky[a] - 1 - dims(to);
                        changed = true;
                    }
                    if ((!blocked(from, side) || from == bright_stone) && out.lamp[a] - 1 - dims(to) > out.lamp[b]) {
                        out.lamp[b] = out.lamp[a] - 1 - dims(to);
                        changed = true;
                    }
                }
                const int axis = static_cast<int>(side / 2);
                if (out.outside[a] != 0 && out.outside[b] == 0 && !stopped(from, axis) && !stopped(to, axis)) {
                    out.outside[b] = 1;
                    changed = true;
                }
            }
        }
    }
    return out;
}

void compare(World& world, const Slow& wanted, Box3 box, const std::vector<PackedSection>& got) {
    CHECK(got.size() == box.size());
    static Cells light;
    for (std::size_t i = 0; i < box.size(); ++i) {
        got[i].unpack(light);
        for (int c = 0; c < 32 * 32 * 32; ++c) {
            const Int3 p = box.place(i) * 32 + Int3{c & 31, c >> 10, c >> 5 & 31};
            if (dark(world.at(p))) {
                continue;
            }
            const std::size_t at = wanted.at(p);
            const unsigned value = light[static_cast<std::size_t>(c)];
            if (sky_of(value) != wanted.sky[at] || lamp_of(value) != wanted.lamp[at] || is_outside(value) != (wanted.outside[at] != 0)) {
                std::println("at {} {} {} kind {}: sky {} lamp {} outside {}, wanted {} {} {}", p.x, p.y, p.z, world.at(p), sky_of(value), lamp_of(value), is_outside(value), wanted.sky[at],
                             wanted.lamp[at], static_cast<int>(wanted.outside[at]));
                CHECK(false);
            }
        }
    }
}

// Ground, houses with floors, windows and doors, holes and loose cells of every kind.
void build_something(World& world, Dice& dice) {
    const Int3 low = world.low(), size = world.high() - low;
    const auto fill = [&](Int3 a, Int3 b, CellId id) {
        for (int y = std::max(a.y, low.y); y < std::min(b.y, world.high().y); ++y) {
            for (int z = std::max(a.z, low.z); z < std::min(b.z, world.high().z); ++z) {
                for (int x = std::max(a.x, low.x); x < std::min(b.x, world.high().x); ++x) {
                    world.at({x, y, z}) = id;
                }
            }
        }
    };
    const auto any = [&](int below) { return static_cast<int>(dice.next(static_cast<std::uint32_t>(below))); };
    // Written one by one, because the order in which arguments are worked out is not fixed.
    const auto somewhere = [&] {
        Int3 p = low;
        p.x += any(size.x);
        p.y += any(size.y);
        p.z += any(size.z);
        return p;
    };
    fill(low, {world.high().x, low.y + 14, world.high().z}, stone);
    for (int n = 0; n < 40; ++n) {
        const Int3 a = somewhere(), one{1, 1, 1};
        Int3 b = a + Int3{4, 4, 4};
        b.x += any(30);
        b.y += any(14);
        b.z += any(30);
        fill(a, b, n % 7 == 0 ? glass : stone);
        fill(a + one, b - one, n % 5 == 0 ? water : nothing);
        const CellId hole = std::array<CellId, 6>{nothing, glass, pane, door, slab, stairs}[static_cast<std::size_t>(any(6))];
        fill({a.x + 2, a.y + 1, b.z - 1}, {a.x + 4, a.y + 3, b.z}, hole);
        if (n % 3 == 0) {
            fill({a.x + 2, b.y - 1, a.z + 1}, {a.x + 3, b.y, b.z - 1}, hole);
        }
    }
    for (int n = 0; n < 3000; ++n) {
        const Int3 p = somewhere();
        world.at(p) = static_cast<CellId>(any(torch));
    }
    // Lamps are bright enough to hide what is wrong elsewhere, so there are only a few.
    for (int n = 0; n < 12; ++n) {
        world.at(somewhere()) = n % 2 == 0 ? torch : bright_stone;
    }
    world.pack();
}

void test_random(const LookTable& looks) {
    Jobs one(1), many(7);
    Dice dice;
    for (int round = 0; round < 3; ++round) {
        World world({{-2, -1, -1}, {3, 2, 3}});
        build_something(world, dice);
        const Slow wanted = slow(world);
        const auto whole = light_sections(looks, world.sections(world.box), world.box, world.top(), one);
        compare(world, wanted, world.box, whole);
        CHECK(whole == light_sections(looks, world.sections(world.box), world.box, world.top(), many));
        // Asked for one at a time, each section gets the same light: it needs nothing beyond the sections around it. Only what
        // lies outside may be decided further away than that, so it is left out here.
        const auto only_light = [](const PackedSection& section) {
            std::vector<CellId> cells(kSectionCells);
            section.unpack(CellsSpan(cells.data(), kSectionCells));
            for (CellId& cell : cells) {
                cell &= 0xff;
            }
            return cells;
        };
        for (std::size_t i = 0; i < world.box.size(); ++i) {
            const auto alone = light_sections(looks, world.sections(world.box), {world.box.place(i), {1, 1, 1}}, world.top(), many);
            CHECK(only_light(alone[0]) == only_light(whole[i]));
        }
    }
}

// A part of the world arrives later. Until then its neighbour is lit from what is known; afterwards it is as if all had been
// there from the start.
void test_arrival(const LookTable& looks) {
    Jobs jobs(4);
    Dice dice;
    World world({{0, 0, 0}, {4, 2, 2}});
    build_something(world, dice);
    const Box3 west{{0, 0, 0}, {2, 2, 2}}, beside{{1, 0, 0}, {1, 2, 2}};
    const auto light = [&](Box3 known, Box3 box) { return light_sections(looks, world.sections(known), box, world.top(), jobs); };
    const auto whole = light(world.box, world.box), before = light(west, west), mended = light(world.box, beside);
    // Each half was lit alone. Starting from that gives the same as starting in the dark.
    const Box3 east{{2, 0, 0}, {2, 2, 2}};
    const auto alone = light(east, east);
    const PackedSection bright(kDaylight), dark_section(0);
    const LightStart start{[&](Int3 p) -> const PackedSection& { return west.contains(p) ? before[west.index(p)] : east.contains(p) ? alone[east.index(p)] : p.y >= 2 ? bright : dark_section; }};
    const auto quicker = light_sections(looks, world.sections(world.box), beside, world.top(), jobs, start);
    std::size_t differ = 0;
    static Cells a, b;
    for (std::size_t i = 0; i < beside.size(); ++i) {
        mended[i].unpack(a);
        whole[world.box.index(beside.place(i))].unpack(b);
        CHECK(std::ranges::equal(a, b, {}, [](CellId v) { return v & 0xff; }, [](CellId v) { return v & 0xff; }));
        differ += before[west.index(beside.place(i))] == mended[i] ? 0 : 1;
        CHECK(quicker[i] == mended[i]);
    }
    CHECK(differ > 0);  // or this test would prove nothing
}

void test_rules(const LookTable& looks) {
    Jobs jobs(2);
    World world({{0, 0, 0}, {2, 2, 1}});
    const auto light_at = [&](Int3 p) {
        world.pack();
        static Cells cells;
        light_sections(looks, world.sections(world.box), world.box, world.top(), jobs)[world.box.index(floor_div(p, 32))].unpack(cells);
        return cells[cell_index(p.x & 31, p.y & 31, p.z & 31)];
    };
    const auto plate = [&](int y, CellId id) {
        for (int i = 0; i < 64 * 32; ++i) {
            world.at({i & 63, y, i >> 6}) = id;
        }
    };
    CHECK(light_at({5, 0, 5}) == kDaylight);
    CHECK(light_sections(looks, world.sections(world.box), world.box, world.top(), jobs)[0].same_everywhere());
    // Under a closed roof it is dark; through a hole a beam falls to the ground and fades sideways, also into the next section.
    plate(40, stone);
    CHECK(light_at({5, 10, 5}) == 0);
    world.at({31, 40, 16}) = nothing;
    CHECK(sky_of(light_at({31, 0, 16})) == 15 && sky_of(light_at({32, 0, 16})) == 14 && sky_of(light_at({40, 3, 16})) == 6 && sky_of(light_at({46, 0, 16})) == 0);
    CHECK(is_outside(light_at({46, 0, 16})));  // there is a way out, however dark it is
    // Glass lets light in, but what is behind it is a room. Water weakens light.
    world.at({31, 40, 16}) = glass;
    CHECK(sky_of(light_at({31, 0, 16})) == 15 && !is_outside(light_at({31, 0, 16})));
    world.at({31, 40, 16}) = water;
    CHECK(sky_of(light_at({31, 40, 16})) == 12 && sky_of(light_at({31, 38, 16})) == 10 && is_outside(light_at({31, 38, 16})));
    // A roof of slabs or stairs is as tight as one of stone.
    plate(40, slab);
    CHECK(light_at({31, 38, 16}) == 0);
    plate(40, stairs);
    CHECK(light_at({31, 38, 16}) == 0);
    world.at({3, 5, 3}) = torch;
    world.at({30, 5, 30}) = bright_stone;
    CHECK(lamp_of(light_at({3, 5, 3})) == 12 && lamp_of(light_at({5, 5, 3})) == 10 && lamp_of(light_at({33, 5, 30})) == 12 && sky_of(light_at({5, 5, 3})) == 0);
    CHECK(throws<std::invalid_argument>([] {
        std::vector<Look> bad(1);
        bad[0].lamp = 16;
        LookTable table(bad);
    }));
}

// One level coarser: the brightest of the eight cells within, and a room stays a room.
void test_coarser(const std::vector<Look>& looks, const LookTable& near) {
    Jobs jobs(3);
    Dice dice;
    World fine({{0, 0, 0}, {2, 2, 2}});
    build_something(fine, dice);
    const auto light = light_sections(near, fine.sections(fine.box), fine.box, fine.top(), jobs);
    const LookTable far(far_looks(looks));
    World coarse({{0, 0, 0}, {1, 1, 1}});
    for (int i = 0; i < 32 * 32 * 32; ++i) {
        coarse.cells[0][static_cast<std::size_t>(i)] = i % 5 == 0 ? stone : nothing;
    }
    for (int y = 0; y < 10; ++y) {
        for (int z = 0; z < 10; ++z) {
            for (int x = 0; x < 10; ++x) {
                const bool wall = x == 0 || y == 0 || z == 0 || x == 9 || y == 9 || z == 9;
                coarse.at({10 + x, 10 + y, 10 + z}) = wall ? (y == 4 ? glass : stone) : nothing;
            }
        }
    }
    coarse.pack();
    static Cells values, small, halved;
    for (std::size_t i = 0; i < fine.box.size(); ++i) {
        light[i].unpack(small);
        halve_light(near, fine.cells[i], small, fine.box.place(i), halved);
    }
    const PackedSection taken = PackedSection::pack(halved), bright(kDaylight), nothing_known(0);
    const LightStart start{[&](Int3 p) -> const PackedSection& { return p == Int3{} ? taken : p.y > 0 ? bright : nothing_known; }, true};
    const auto got = light_sections(far, coarse.sections(coarse.box), coarse.box, 1, jobs, start);
    got[0].unpack(values);
    for (int i = 0; i < 32 * 32 * 32; ++i) {
        const Int3 p{i & 31, i >> 10, i >> 5 & 31};
        if (coarse.at(p) == stone) {
            continue;
        }
        int sky = 0, lamp = 0;
        for (int part = 0; part < 8; ++part) {
            const Int3 q = p * 2 + Int3{part & 1, part >> 1 & 1, part >> 2};
            if (!dark(fine.at(q))) {
                light[fine.box.index(floor_div(q, 32))].unpack(small);
                const unsigned value = small[cell_index(q.x & 31, q.y & 31, q.z & 31)];
                sky = std::max(sky, sky_of(value));
                lamp = std::max(lamp, lamp_of(value));
            }
        }
        const unsigned value = values[static_cast<std::size_t>(i)];
        CHECK(sky_of(value) == sky && lamp_of(value) == lamp);
    }
    CHECK(!is_outside(values[cell_index(15, 14, 15)]) && !is_outside(values[cell_index(10, 14, 15)]) && is_outside(values[cell_index(31, 31, 31)]));
}

}  // namespace

int main() {
    const std::vector<Look> looks = sample_looks();
    const auto table = std::make_unique<LookTable>(looks);
    test_rules(*table);
    test_random(*table);
    test_arrival(*table);
    test_coarser(looks, *table);
}
