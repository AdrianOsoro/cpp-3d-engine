// A room whose walls are cells, one of boxes and one of triangles stand in the same light; and a cell that glows is a lamp with as much light as its faces send.
#include "engine/view/cells_in_light.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <print>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/voxel/looks.hpp"

using namespace engine;

namespace {

constexpr Material kStone{.red = 0.5F, .green = 0.4F, .blue = 0.3F};
// The walls round a room of 6 x 4 x 8 metres with a door, in whole metres.
struct Slab {
    Int3 low, high;
};
constexpr std::array<Slab, 8> kWalls{{{{4, 4, 4}, {12, 5, 14}}, {{4, 9, 4}, {12, 10, 14}}, {{4, 5, 4}, {5, 9, 14}}, {{11, 5, 4}, {12, 9, 14}}, {{5, 5, 13}, {11, 9, 14}},
                                     {{5, 5, 4}, {7, 9, 5}}, {{9, 5, 4}, {11, 9, 5}}, {{7, 8, 4}, {9, 9, 5}}}};
Vec3 corner_of(Int3 at) { return {static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(at.z)}; }

void build_of_cells(BouncedLight& light) {
    std::vector<Look> looks(2);
    looks[0].empty = true;
    Cells cells{};
    for (const Slab& wall : kWalls) {
        for (int y = wall.low.y; y < wall.high.y; ++y) {
            for (int z = wall.low.z; z < wall.high.z; ++z) {
                for (int x = wall.low.x; x < wall.high.x; ++x) {
                    cells[cell_index(x, y, z)] = 1;
                }
            }
        }
    }
    const Mesh mesh = Mesher().build(LookTable(looks), cells, {});
    add_cells(light, mesh, {}, 1, std::array{kStone}, {});
}
BoxModel model_of(const Material& material) {
    BoxModel model{.name = "room", .drives = {}, .parts = {ModelPart{}}, .boxes = {}, .palette = {material}, .colours = 1};
    std::ranges::transform(kWalls, std::back_inserter(model.boxes), [](const Slab& wall) { return ModelBox{.low = corner_of(wall.low), .high = corner_of(wall.high)}; });
    return model;
}
void build_of_triangles(BouncedLight& light) {
    for (const Slab& wall : kWalls) {
        const Vec3 low = corner_of(wall.low), size = corner_of(wall.high) - low;
        Shape shape;
        for (int i = 0; i < 8; ++i) {
            shape.corners.push_back({.at = low + Vec3{(i & 1) != 0 ? size.x : 0, (i & 2) != 0 ? size.y : 0, (i & 4) != 0 ? size.z : 0}});
        }
        shape.triangles = {0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6};
        light.add(shape, {}, {kStone.red, kStone.green, kStone.blue});
    }
}

void test_one_room_one_light(Jobs& jobs) {
    const Lamp lamp{.at = {8, 8, 11}, .light = {0.3F, 0.3F, 0.2F}, .reach = 20};
    std::array<std::vector<Probe>, 3> made;
    for (std::size_t how = 0; how < made.size(); ++how) {
        BouncedLight light({.low = {3.6, 5.5, 2.7}, .counts = {6, 3, 8}, .apart = 1.5F});
        if (how == 0) {
            build_of_cells(light);
        } else if (how == 1) {
            light.add(model_of(kStone), {});
        } else {
            build_of_triangles(light);
        }
        light.use_lamps({&lamp, 1});
        const LightProbes all = light.under(afternoon(), jobs);
        made[how].assign(all.probes.begin(), all.probes.end());
        made[how].insert(made[how].end(), all.wide_probes.begin(), all.wide_probes.end());
    }
    double worst = 0;
    int within = 0;
    for (std::size_t i = 0; i < made[0].size(); ++i) {
        within += made[0][i].counts == 0 ? 1 : 0;
        for (const std::size_t other : {1U, 2U}) {
            CHECK(made[0][i].counts == made[other][i].counts);
            for (std::size_t side = 0; side < 6; ++side) {
                const float a = made[0][i].light[side].y, b = made[other][i].light[side].y;
                worst = std::max(worst, static_cast<double>(std::abs(a - b) / std::max(a, 1e-3F)));
            }
        }
    }
    std::println("a room of cells, of boxes and of triangles: the light in it is at most {:.3f} % apart; {} probes lie in its walls", worst * 100, within);
    CHECK(worst < 0.02 && within > 0);
}

// What glows lights with what it is told to, and glass stands in nobody's way.
void test_what_is_left_out() {
    BouncedLight light({.low = {}, .counts = {2, 2, 2}, .apart = 1});
    const Material glass{.red = 1, .green = 1, .blue = 1, .opacity = 0.3F};
    light.add(model_of(glass), {});
    CHECK(light.triangles() == 0);
    std::vector<Look> looks(2);
    looks[0].empty = true;
    Cells cells{};
    cells[cell_index(8, 8, 8)] = 1;
    const Mesh mesh = Mesher().build(LookTable(looks), cells, {});
    const std::array lamp{Material{.glows = true}};
    add_cells(light, mesh, {}, 1, lamp, {});
    CHECK(light.triangles() == 0);
    add_cells(light, mesh, {}, 1, lamp, Vec3{1, 1, 1});
    CHECK(light.triangles() == 12);
    const std::uint64_t before = light.revision();
    light.clear();
    CHECK(light.triangles() == 0 && light.revision() != before);
}

// A cube that shines with 1 and hangs free: all round it at any distance, what arrives is what its six faces send, which is 6 pi. In the measure of Lamp::light,
// where a face that is lit by pi shows 1, that is 6.
void test_lamp_of_cell() {
    const Lamp lamp = lamp_of_cell({2, 3, 4}, {1, 1, 1}, 6);
    CHECK(lamp.at == (Place{2.5, 3.5, 4.5}) && lamp.shadows);
    const float on_ball = lamp.light.x * lamp_left(2, 1e6F) * 4 * std::numbers::pi_v<float> * 4;
    std::println("a cube of one metre that shines with 1: {:.4f} arrives on a ball round it, its faces send 6", on_ball);
    CHECK(std::abs(on_ball - 6) < 0.001F);
    // Against the exact light of one such face four metres away: 2 % of its own, as in nature, where the levels of cells say 54 and more.
    const float below = lamp_of_cell({0, 0, 0}, {1, 1, 1}, 5).light.x * lamp_left(4.5F, 24);
    std::println("four metres under a lamp on the ceiling: {:.4f}; one face alone, exactly: 0.0195; the level of that cell: {:.2f}", below, std::pow(11.0 / 15, 2));
    CHECK(below > 0.0195F * 0.9F && below < 0.0195F * 1.3F);
}

}  // namespace

int main() {
    Jobs jobs;
    test_one_room_one_light(jobs);
    test_what_is_left_out();
    test_lamp_of_cell();
    std::println("ok");
}
