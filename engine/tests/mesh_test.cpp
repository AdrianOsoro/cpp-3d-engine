// The quick mesher against the simple slow way: cut every cell into 16 x 16 x 16 fine ones and look at each fine side.
#include "engine/voxel/mesh.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <print>
#include <set>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

enum : CellId { nothing, stone, grass, glass, blue_glass, leaves, slab, top_slab, stairs, fence, pane, water, thin, kinds };

std::vector<Look> sample_looks() {
    std::vector<Look> looks(kinds);
    for (std::size_t id = 0; id < looks.size(); ++id) {
        looks[id].body = static_cast<std::uint16_t>(id);
        looks[id].material.fill(static_cast<std::uint16_t>(id));
    }
    looks[nothing].empty = true;
    looks[grass].material[index_of(Side::up)] = 100;
    looks[glass].layer = looks[blue_glass].layer = looks[pane].layer = Layer::see_through;
    looks[water].layer = Layer::water;
    looks[leaves].layer = Layer::cut_out;
    looks[slab].boxes = {{{0, 0, 0}, {16, 8, 16}}};
    looks[top_slab].boxes = {{{0, 8, 0}, {16, 16, 16}}};
    looks[stairs].boxes = {{{0, 0, 0}, {16, 8, 16}}, {{0, 4, 0}, {16, 16, 8}}};  // the boxes overlap: only the outside counts
    looks[fence].boxes = {{{6, 0, 6}, {10, 16, 10}}, {{0, 6, 7}, {16, 15, 9}}};
    looks[pane].boxes = {{{0, 0, 7}, {16, 16, 9}}};
    looks[water].boxes = {{{0, 0, 0}, {16, 14, 16}}};
    looks[water].fills_under_itself = true;
    looks[thin].boxes = {{{0, 0, 0}, {16, 1, 16}}};
    return looks;
}

// A section and one cell of each neighbour, as the test sees it.
struct Scene {
    std::vector<CellId> cells = std::vector<CellId>(34 * 34 * 34, nothing);
    CellId& at(int x, int y, int z) { return cells[static_cast<std::size_t>(((y + 1) * 34 + z + 1) * 34 + x + 1)]; }  // -1..32
};

constexpr std::array<Int3, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};

Mesh fast(Scene& scene, const LookTable& table) {
    static Mesher mesher;
    static Cells cells;
    std::vector<Borders> borders;
    std::array<const Borders*, 6> beyond{};
    for (const Side side : kSides) {
        const Int3 s = kSteps[index_of(side)];
        cells.fill(nothing);
        for (int a = 0; a < 32; ++a) {
            for (int b = 0; b < 32; ++b) {
                // The neighbour's own cells next to us, moved into its section.
                const Int3 here{s.x != 0 ? (s.x > 0 ? 32 : -1) : a, s.y != 0 ? (s.y > 0 ? 32 : -1) : s.x != 0 ? a : b, s.z != 0 ? (s.z > 0 ? 32 : -1) : b};
                cells[cell_index(here.x & 31, here.y & 31, here.z & 31)] = scene.at(here.x, here.y, here.z);
            }
        }
        borders.push_back(Borders::of(PackedSection::pack(cells), cells));
    }
    for (std::size_t i = 0; i < 6; ++i) {
        beyond[i] = &borders[i];
    }
    for (int y = 0; y < 32; ++y) {
        for (int z = 0; z < 32; ++z) {
            for (int x = 0; x < 32; ++x) {
                cells[cell_index(x, y, z)] = scene.at(x, y, z);
            }
        }
    }
    std::vector<RimCell> rim;
    for (int y = -1; y <= 32; ++y) {
        for (int z = -1; z <= 32; ++z) {
            for (int x = -1; x <= 32; ++x) {
                if ((x < 0 || x > 31) + (y < 0 || y > 31) + (z < 0 || z > 31) >= 2) {
                    rim.push_back({{x, y, z}, scene.at(x, y, z)});
                }
            }
        }
    }
    return mesher.build(table, cells, beyond, rim);
}

// One fine square of a surface as one number: where it is, which way it looks, and what it is made of.
std::uint64_t square(Int3 p, Side side, std::uint32_t material, std::size_t layer) {
    return static_cast<std::uint64_t>(p.x) | static_cast<std::uint64_t>(p.y) << 10 | static_cast<std::uint64_t>(p.z) << 20 |
           std::uint64_t{index_of(side)} << 30 | std::uint64_t{material} << 33 | std::uint64_t{layer} << 49;
}

std::vector<std::uint64_t> squares_of(const Mesh& mesh) {
    std::vector<std::uint64_t> out;
    for (std::size_t layer = 0; layer < kLayers; ++layer) {
        const auto part = mesh.part(layer);
        CHECK(part.size() % 4 == 0);
        for (std::size_t i = 0; i < part.size(); i += 4) {
            const auto place = [&](std::size_t n) { return Int3{part[i + n].x(), part[i + n].y(), part[i + n].z()}; };
            const Side side = part[i].side();
            // Anticlockwise from outside: the first corner's two edges span an area towards the side.
            const Int3 a = place(1) - place(0), b = place(2) - place(0), s = kSteps[index_of(side)];
            const Int3 cross{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
            CHECK(cross.x * s.x + cross.y * s.y + cross.z * s.z > 0);
            Int3 low = place(0), high = place(0);
            for (std::size_t n = 1; n < 4; ++n) {
                CHECK(part[i + n].look == part[i].look);
                const Int3 p = place(n);
                low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
                high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
            }
            const int flat = (low.x == high.x) + (low.y == high.y) + (low.z == high.z);
            CHECK(flat == 1);
            // Named after the fine cell behind the surface.
            const Int3 behind = is_positive(side) ? low - Int3{std::abs(s.x), std::abs(s.y), std::abs(s.z)} : low;
            for (int y = 0; y < std::max(1, high.y - low.y); ++y) {
                for (int z = 0; z < std::max(1, high.z - low.z); ++z) {
                    for (int x = 0; x < std::max(1, high.x - low.x); ++x) {
                        out.push_back(square(behind + Int3{x, y, z}, side, part[i].material(), layer));
                    }
                }
            }
        }
    }
    std::ranges::sort(out);
    CHECK(std::ranges::adjacent_find(out) == out.end());  // no surface twice
    return out;
}

struct Slow {
    std::vector<std::uint64_t> shown;    // must be drawn
    std::vector<std::uint64_t> covered;  // on a cell's border and hidden: may be drawn if the rest of its rectangle shows
};

Slow slow(Scene& scene, const std::vector<Look>& looks, Int3 low, Int3 high) {
    const auto filled = [&](Int3 cell, Int3 fine) {
        const CellId id = scene.at(cell.x, cell.y, cell.z);
        const Look& look = looks[id];
        if (look.empty) {
            return false;
        }
        if (look.boxes.empty() || (look.fills_under_itself && cell.y < 32 && looks[scene.at(cell.x, cell.y + 1, cell.z)].body == look.body)) {
            return true;
        }
        return std::ranges::any_of(look.boxes, [&](const Box& box) {
            return fine.x >= box.low[0] && fine.x < box.high[0] && fine.y >= box.low[1] && fine.y < box.high[1] && fine.z >= box.low[2] && fine.z < box.high[2];
        });
    };
    Slow out;
    for (int i = 0; i < (high.x - low.x) * (high.y - low.y) * (high.z - low.z); ++i) {
        const Int3 size = high - low, cell = low + Int3{i % size.x, i / size.x % size.y, i / size.x / size.y};
        if (cell.x < 0 || cell.y < 0 || cell.z < 0 || cell.x > 31 || cell.y > 31 || cell.z > 31 || looks[scene.at(cell.x, cell.y, cell.z)].empty) {
            continue;
        }
        const Look& look = looks[scene.at(cell.x, cell.y, cell.z)];
        for (int f = 0; f < 4096; ++f) {
            const Int3 fine{f & 15, f >> 4 & 15, f >> 8};
            if (!filled(cell, fine)) {
                continue;
            }
            for (const Side side : kSides) {
                const Int3 next = fine + kSteps[index_of(side)];
                const Int3 inside{next.x & 15, next.y & 15, next.z & 15};
                const auto here = square(cell * 16 + fine, side, look.material[index_of(side)], static_cast<std::size_t>(look.layer));
                if (inside == next) {
                    if (!filled(cell, next)) {
                        out.shown.push_back(here);
                    }
                    continue;
                }
                const Int3 beyond = cell + kSteps[index_of(side)];
                const Look& other = looks[scene.at(beyond.x, beyond.y, beyond.z)];
                const bool hides = (other.layer == Layer::solid || other.body == look.body) && filled(beyond, inside);
                (hides ? out.covered : out.shown).push_back(here);
            }
        }
    }
    std::ranges::sort(out.shown);
    std::ranges::sort(out.covered);
    return out;
}

void test_random(const std::vector<Look>& looks, const LookTable& table) {
    Dice dice;
    for (int round = 0; round < 60; ++round) {
        Scene scene;
        // A small cluster, often across the section's border, so that neighbours matter.
        const auto place = [&] { return static_cast<int>(dice.next(28)) - 1; };
        const Int3 low = round % 3 == 0 ? Int3{-1, -1, 27} : Int3{place(), place(), place()}, high = low + Int3{6, 6, 6};
        const bool only_cubes = round % 2 == 0;
        const std::uint32_t density = 2 + dice.next(8);
        for (int y = low.y; y < high.y; ++y) {
            for (int z = low.z; z < high.z; ++z) {
                for (int x = low.x; x < high.x; ++x) {
                    if (dice.next(10) < density) {
                        scene.at(x, y, z) = static_cast<CellId>(1 + dice.next(only_cubes ? leaves : kinds - 1));
                    }
                }
            }
        }
        const std::vector<std::uint64_t> drawn = squares_of(fast(scene, table));
        const Slow wanted = slow(scene, looks, low, high);
        if (only_cubes) {
            CHECK(drawn == wanted.shown);
        }
        CHECK(std::ranges::includes(drawn, wanted.shown));
        std::vector<std::uint64_t> extra;
        std::ranges::set_difference(drawn, wanted.shown, std::back_inserter(extra));
        CHECK(std::ranges::includes(wanted.covered, extra));
    }
}

// What keeps light of the sky from corners: which cells do, those beyond the section's edges and corners too, and how dark
// each corner of a face gets, counted straight from the cells.
void test_shades(const std::vector<Look>& looks, const LookTable& table) {
    Dice dice;
    int dark = 0;
    for (int round = 0; round < 30; ++round) {
        Scene scene;
        const auto place = [&] { return static_cast<int>(dice.next(28)) - 1; };
        const Int3 low = round % 3 == 0 ? Int3{-1, -1, 27} : round % 3 == 1 ? Int3{27, 27, -1} : Int3{place(), place(), place()};
        const std::uint32_t density = 1 + dice.next(7);
        for (int i = 0; i < 6 * 6 * 6; ++i) {
            if (dice.next(10) < density) {
                scene.at(low.x + i % 6, low.y + i / 36, low.z + i / 6 % 6) = static_cast<CellId>(1 + dice.next(kinds - 1));
            }
        }
        const Mesh mesh = fast(scene, table);
        const auto filled = [&](Int3 p) {
            const CellId id = scene.at(p.x, p.y, p.z);
            return id == stone || id == grass || id == leaves;
        };
        const int lowest = mesh.shading.low(), layers = static_cast<int>(mesh.shading.words().size() / ShadingCells::kLayer);
        for (int i = 0; i < 34 * 34 * 34; ++i) {
            const Int3 p{i % 34 - 1, i / 34 / 34 - 1, i / 34 % 34 - 1};
            CHECK(mesh.shading.at(p) == (p.y >= lowest && p.y < lowest + layers && filled(p)));  // that nothing is missing shows below
        }
        for (std::size_t i = 0; i < mesh.starts[3]; i += 4) {
            const Side side = mesh.vertices[i].side();
            const Int3 out = kSteps[index_of(side)];
            const Vertex& first = mesh.vertices[i];  // the lowest corner: the first cell of the rectangle begins there
            if ((first.place & 0x00f03c0fU) != 0) {
                continue;  // of a shape, inside its cell
            }
            const Int3 at{first.x() / 16, first.y() / 16, first.z() / 16}, front = is_positive(side) ? at : at + out;
            const int u = u_axis_of(side), v = v_axis_of(side);
            const auto along = [](int axis, int by) { return Int3{axis == 0 ? by : 0, axis == 1 ? by : 0, axis == 2 ? by : 0}; };
            std::array<double, 4> dark_at{};  // by u, then v
            for (const int du : {-1, 1}) {
                for (const int dv : {-1, 1}) {
                    const bool a = filled(front + along(u, du)), b = filled(front + along(v, dv)), c = filled(front + along(u, du) + along(v, dv));
                    const int count = a && b ? 3 : a + b + c;
                    // Just inside the corner, or it would belong to the next cell.
                    const Int3 high = along(u, du > 0 ? 1 : 0) + along(v, dv > 0 ? 1 : 0), inwards = along(u, -du) + along(v, -dv);
                    const auto coordinate = [](int whole, int end, int in) { return static_cast<float>(whole + end) + static_cast<float>(in) * 1e-4F; };
                    const float open = open_to_sky(mesh.shading, side, {coordinate(at.x, high.x, inwards.x), coordinate(at.y, high.y, inwards.y), coordinate(at.z, high.z, inwards.z)});
                    CHECK(std::abs(open - (1 - 0.25F * static_cast<float>(count))) < 1e-3F);
                    dark_at[(dv > 0 ? 2U : 0U) + (du > 0 ? 1U : 0U)] = count;
                    dark += count > 0 ? 1 : 0;
                }
            }
            // In the middle, half a cell from everything, it is by so much nearer to the lighter of two corners.
            const auto between = [](double a, double b) { return std::min(a, b) + std::abs(a - b) * (1 - std::sqrt(2.0) * 0.5 / std::sqrt(1.25)); };
            const double sum = between(between(dark_at[0], dark_at[1]), between(dark_at[2], dark_at[3]));
            const auto middle = [&](int whole, int axis) { return static_cast<float>(whole) + (axis == axis_of(side) ? 0.0F : 0.5F); };
            CHECK(std::abs(static_cast<double>(open_to_sky(mesh.shading, side, {middle(at.x, 0), middle(at.y, 1), middle(at.z, 2)})) - (1 - 0.25 * sum)) < 1e-5);
        }
    }
    CHECK(dark > 1000);
    {
        // A slab beside a wall lies half a cell deeper, so the wall in its own layer shades it. A slab shades nothing itself.
        Scene scene;
        scene.at(5, 5, 5) = slab;
        scene.at(6, 5, 5) = stone;
        const Mesh mesh = fast(scene, table);
        CHECK(open_to_sky(mesh.shading, Side::up, {5.99F, 5.5F, 5.5F}) < 0.81F && open_to_sky(mesh.shading, Side::up, {5.01F, 5.5F, 5.5F}) > 0.99F);
        CHECK(open_to_sky(mesh.shading, Side::west, {6, 5.9F, 5.5F}) == 1);
    }
    {
        // A block that glows takes no light away from what lies beside it.
        std::vector<Look> lit = looks;
        lit[stone].light = 15;
        const auto with_lamp = std::make_unique<LookTable>(lit);
        Scene scene;
        scene.at(5, 5, 5) = grass;
        scene.at(6, 6, 5) = stone;
        CHECK(open_to_sky(fast(scene, table).shading, Side::up, {5.99F, 6, 5.5F}) < 0.81F);
        CHECK(open_to_sky(fast(scene, *with_lamp).shading, Side::up, {5.99F, 6, 5.5F}) == 1);
    }
    CHECK(looks[leaves].layer == Layer::cut_out);
}

// Where light comes from that arrives at a point of the floor: at [0] the part straight from the sky, at [n] what was thrown back n times
// on its way, if nothing were lost there. Followed backwards, along many rays by chance. Everything below y = 5 is filled, and walls are one block high.
template <typename Wall>
std::array<double, 4> ways_of_light(Wall wall, double x, double z) {
    constexpr int kRays = 40000;
    Dice dice;
    const auto chance = [&] { return (dice.next(1U << 20) + 0.5) / (1U << 20); };
    std::array<double, 4> ways{};
    for (int ray = 0; ray < kRays; ++ray) {
        std::array<double, 3> at{x, 5, z};
        std::size_t out = 1;    // the axis of the face where the ray begins
        double outward = 1;     // and which way that face looks
        for (std::size_t back = 0; back < ways.size(); ++back) {
            // To all sides, but more often the steeper: that is how much such light counts.
            const double round = chance() * 2 * std::numbers::pi, square = chance(), flat = std::sqrt(square);
            std::array<double, 3> way{};
            way[out] = outward * std::sqrt(1 - square);
            way[(out + 1) % 3] = flat * std::cos(round);
            way[(out + 2) % 3] = flat * std::sin(round);
            std::array<int, 3> cell{};
            for (std::size_t i = 0; i < 3; ++i) {
                cell[i] = static_cast<int>(std::floor(at[i] + (i == out ? outward * 0.5 : 0)));
            }
            bool hit = false;
            while (!hit && cell[1] < 6 && std::abs(cell[0]) < 60 && std::abs(cell[2]) < 60) {
                double far = 1e30;
                std::size_t axis = 0;
                for (std::size_t i = 0; i < 3; ++i) {
                    const double next = way[i] == 0 ? 1e30 : (cell[i] + (way[i] > 0 ? 1 : 0) - at[i]) / way[i];
                    if (next < far) {
                        far = next;
                        axis = i;
                    }
                }
                std::array<int, 3> beyond = cell;
                beyond[axis] += way[axis] > 0 ? 1 : -1;
                if (beyond[1] < 5 || (beyond[1] == 5 && wall(beyond[0], beyond[2]))) {
                    hit = true;
                    for (std::size_t i = 0; i < 3; ++i) {
                        at[i] = i == axis ? cell[i] + (way[i] > 0 ? 1 : 0) : at[i] + way[i] * far;
                    }
                    out = axis;
                    outward = way[axis] > 0 ? -1 : 1;
                }
                cell = beyond;
            }
            if (!hit) {
                ways[back] += 1.0 / kRays;
                break;
            }
        }
    }
    return ways;
}

// The shade against the truth. With black walls: at the foot of a wall, and where two walls meet, it is the same; further out it may be
// lighter by what each wall still hides one block away, where the shade ends: 0.15. With walls that throw light back: the
// curve for that is right within 0.05, which is half of how far single points lie from it in figure 6 of the paper it is from.
void test_shade_is_true(const LookTable& table) {
    struct Case {
        const char* name;
        bool (*wall)(int x, int z);
        double along;  // how z grows with the distance from the wall
        double z, at_foot;
        int walls;
    };
    const std::array<Case, 3> cases{{{"a wall", [](int x, int) { return x == 5; }, 0, 16.5, 0.5, 1},
                                     {"two walls that meet", [](int x, int z) { return x == 5 || z == 5; }, 1, 6, 0.75, 2},
                                     {"a single block", [](int x, int z) { return x == 5 && z == 5; }, 1, 6, 0.25, 1}}};
    for (const Case& one : cases) {
        Scene scene;
        for (int i = 0; i < 34 * 34; ++i) {
            const int x = i % 34 - 1, z = i / 34 - 1;
            scene.at(x, 4, z) = stone;
            scene.at(x, 5, z) = one.wall(x, z) ? stone : nothing;
        }
        const Mesh mesh = fast(scene, table);
        for (const double d : {0.01, 0.25, 0.5, 0.75, 0.99}) {
            const double x = 6 + d, z = one.z + one.along * d;
            const std::array<double, 4> ways = ways_of_light(one.wall, x, z);
            const double hidden = 1 - ways[0], shade = 1 - static_cast<double>(open_to_sky(mesh.shading, Side::up, {static_cast<float>(x), 5, static_cast<float>(z)}));
            std::print("{:20} {:.2f} blocks away: hides {:.3f}, shade {:.3f};", one.name, d, hidden, shade);
            CHECK(d > 0.02 || (std::abs(hidden - one.at_foot) < 0.03 && std::abs(shade - one.at_foot) < 0.03));
            CHECK(shade < hidden + 0.03 && shade > hidden - 0.15 * one.walls - 0.02);
            for (const double back : {0.05, 0.3, 0.8}) {
                const double arrives = ways[0] + back * (ways[1] + back * (ways[2] + back * ways[3]));
                const auto curve = [&](double open) { return static_cast<double>(with_light_thrown_back(static_cast<float>(open), {static_cast<float>(back), 0, 0}).x); };
                std::print(" throws back {}: arrives {:.3f}, curve {:.3f}, drawn {:.3f};", back, arrives, curve(ways[0]), curve(1 - shade));
                CHECK(std::abs(curve(ways[0]) - arrives) < 0.05);
                CHECK(d > 0.02 || std::abs(curve(1 - shade) - arrives) < 0.05);
            }
            std::println("");
        }
    }
    for (int i = 0; i <= 100; ++i) {
        float before = 0;
        for (int k = 0; k <= 100; ++k) {
            const float open = static_cast<float>(i) / 100, now = with_light_thrown_back(open, {static_cast<float>(k) / 100, 0, 0}).x;
            CHECK(now >= open && now <= 1 && now >= before);  // paler is never darker
            CHECK((k > 0 && i < 100) || std::abs(now - open) < 1e-6F);
            before = now;
        }
    }
}

void test_joining(const LookTable& table) {
    const auto rectangles = [&](Scene& scene) { return fast(scene, table).rectangles(); };
    {
        Scene scene;
        CHECK(fast(scene, table).empty());
        for (int i = 0; i < 32 * 32; ++i) {
            scene.at(i & 31, 5, i >> 5) = stone;
        }
        CHECK(rectangles(scene) == 6);  // a plate of 1024 blocks is one box
        scene.at(4, 5, 4) = grass;      // its upper side splits the top into a few, its other sides are of another material too
        CHECK(rectangles(scene) > 6 && rectangles(scene) <= 14);
    }
    for (const auto& [id, faces] : {std::pair{slab, 6U}, {stairs, 10U}, {pane, 6U}, {water, 6U}, {leaves, 6U}, {glass, 6U}}) {
        Scene scene;
        for (int x = 3; x < 20; ++x) {
            scene.at(x, 9, 7) = id;
        }
        CHECK(rectangles(scene) == faces);  // a row is as cheap as a single one
    }
    {
        // A pond: one surface, no walls or sheets inside, and filled up to the top below the surface.
        Scene scene;
        for (int i = 0; i < 4 * 4 * 4; ++i) {
            scene.at(10 + (i & 3), 10 + (i >> 4), 10 + (i >> 2 & 3)) = water;
        }
        const Mesh mesh = fast(scene, table);
        int highest = 0;
        for (const Vertex& v : mesh.layer(Layer::water)) {
            highest = std::max(highest, v.y());
        }
        CHECK(highest == 13 * 16 + 14 && mesh.rectangles() <= 10);
    }
    {
        // Deep water that goes on in every section around: no wall inside it where sections meet. Whether water just beyond an edge
        // is filled up to its top is only known from the cell above that one, in a section that touches this one at an edge.
        Scene scene;
        for (int i = 0; i < 34 * 34 * 34; ++i) {
            scene.at(i % 34 - 1, i / 34 / 34 - 1, i / 34 % 34 - 1) = water;
        }
        CHECK(fast(scene, table).empty());
    }
    {
        // Wholly under the ground nothing is drawn, and what is not known does not show as a wall.
        Scene scene;
        std::ranges::fill(scene.cells, CellId{stone});
        CHECK(fast(scene, table).empty());
        static Mesher mesher;
        static Cells cells;
        cells.fill(stone);
        CHECK(mesher.build(table, cells, {}).empty());
        cells[cell_index(31, 4, 4)] = kUnknown;
        CHECK(mesher.build(table, cells, {}).empty());
    }
}

void test_skirts(const LookTable& table) {
    // Ground up to y 9 here and in the neighbours: on each of the four sides the skirt goes down two cells, and no further.
    Scene scene;
    for (int y = -1; y < 10; ++y) {
        for (int z = -1; z < 33; ++z) {
            for (int x = -1; x < 33; ++x) {
                scene.at(x, y, z) = stone;
            }
        }
    }
    const Mesh mesh = fast(scene, table);
    CHECK(mesh.rectangles() == 1);
    for (const Side side : {Side::east, Side::west, Side::south, Side::north}) {
        const auto skirt = mesh.skirt(side);
        CHECK(skirt.size() == 4);
        CHECK(std::ranges::min(skirt, {}, &Vertex::y).y() == 8 * 16 && std::ranges::max(skirt, {}, &Vertex::y).y() == 10 * 16);
    }
    CHECK(mesh.skirt(Side::up).empty() && mesh.skirt(Side::down).empty());
}

void test_far(const std::vector<Look>& looks) {
    const std::vector<Look> far = far_looks(looks);
    CHECK(far[nothing].empty && far[fence].empty && far[thin].empty && far[pane].empty);
    CHECK(!far[slab].empty && far[slab].boxes.empty() && !far[leaves].empty);
    CHECK(far[slab].layer == Layer::solid && far[leaves].layer == Layer::solid && far[water].layer == Layer::water && far[water].hides_ground);
    // A lake of far water on stone: its surface is still water, and the bed below it is not drawn.
    const auto far_table = std::make_unique<LookTable>(far);
    Scene scene;
    for (int z = -1; z < 33; ++z) {
        for (int x = -1; x < 33; ++x) {
            for (int y = -1; y < 10; ++y) {
                scene.at(x, y, z) = y < 8 ? stone : water;
            }
        }
    }
    const Mesh lake = fast(scene, *far_table);
    CHECK(lake.rectangles() == 1 && lake.layer(Layer::water).size() == 4 && lake.layer(Layer::solid).empty());
    CHECK(throws<std::invalid_argument>([] {
        std::vector<Look> bad(1);
        bad[0].boxes = {{{4, 0, 0}, {4, 16, 16}}};
        LookTable table(bad);
    }));
}

}  // namespace

int main() {
    const std::vector<Look> looks = sample_looks();
    const auto table = std::make_unique<LookTable>(looks);
    test_joining(*table);
    test_skirts(*table);
    test_far(looks);
    test_random(looks, *table);
    test_shades(looks, *table);
    test_shade_is_true(*table);
}
