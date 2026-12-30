// The clouds of the sky in what mirrors: a floor of polished metal shows the sky above it with all its clouds, a rough one a blurred
// sky, and one that is as rough as can be nothing of them.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/shape.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 320, kHeight = 200, kTile = 20;
using Picture = std::vector<std::uint8_t>;

Mesh floor_of(std::uint16_t material) {  // 32 by 32 cells, one high
    Mesh mesh;
    const auto corner = [&](std::uint32_t x, std::uint32_t z) {
        mesh.vertices.push_back({.place = x | 16U << 10 | z << 20, .look = material | static_cast<std::uint32_t>(index_of(Side::up)) << 16});
    };
    corner(0, 0), corner(0, 512), corner(512, 512), corner(512, 0);
    std::ranges::fill(mesh.starts, 4U);
    mesh.starts[0] = 0;
    return mesh;
}

Shape plate_of(float wide) {
    Shape out;
    for (const Vec3 at : {Vec3{-wide, 0, wide}, Vec3{wide, 0, wide}, Vec3{wide, 0, -wide}, Vec3{-wide, 0, -wide}}) {
        out.corners.push_back({.at = at});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}

// The mean of each tile. Clouds are softer in a mirror than in the sky, so single pixels may differ.
std::vector<double> tiles(const Picture& picture, bool upside_down) {
    std::vector<double> sums(static_cast<std::size_t>(kWidth / kTile * (kHeight / kTile)));
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const int row = upside_down ? kHeight - 1 - y : y;
            for (int colour = 0; colour < 3; ++colour) {
                sums[static_cast<std::size_t>(y / kTile * (kWidth / kTile) + x / kTile)] += picture[static_cast<std::size_t>((row * kWidth + x) * 3 + colour)] / (3.0 * kTile * kTile);
            }
        }
    }
    return sums;
}
double most_apart(const std::vector<double>& a, const std::vector<double>& b) {
    double most = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        most = std::max(most, std::abs(a[i] - b[i]));
    }
    return most;
}

struct Floors {
    explicit Floors(Card& card) : painter(card, kWidth, kHeight, 1) {
        painter.use_daylight(day);
        std::vector<Material> looks;
        for (const float rough : {0.0F, 0.4F, 1.0F}) {
            looks.push_back({.red = 1, .green = 1, .blue = 1, .rough = rough, .metal = 1});
        }
        painter.use_materials(looks);
        for (std::uint16_t i = 0; i < looks.size(); ++i) {
            floors[i] = painter.keep(floor_of(i));
        }
        plate = painter.keep_shape(plate_of(30));
    }
    // The floor from two metres above it, or without one the sky that it has to show. Away from the sun, whose glint is another matter.
    Picture look(std::optional<std::size_t> floor, bool of_shape = false) {
        const double up = floor || of_shape ? -0.7 : 0.7;
        std::vector<DrawItem> items;
        if (floor) {
            for (const double x : {-32.0, 0.0}) {
                for (const double z : {-32.0, 0.0}) {
                    items.push_back({.mesh = floors[*floor], .corner = {x, -3, z}});
                }
            }
        }
        const Camera camera = Camera::looking({}, {-day.to_sun.x, up, -day.to_sun.z}, 50, kWidth, kHeight);
        const ShapeThing thing{.at = placement(Transform{{0, -2, 0}, {}}, camera.eye), .surface = {.red = 1, .green = 1, .blue = 1, .rough = 0, .metal = 1}};
        const ShapeGroup group{.shape = plate, .things = {&thing, 1}};
        painter.place_shapes(of_shape ? std::span(&group, 1) : std::span<const ShapeGroup>());
        painter.draw(camera, items);
        return painter.rgb();
    }
    CardPainter painter;
    Daylight day = daylight_at(unit(Vec3{0.3F, 0.5F, 0.4F}));
    std::array<MeshHandle, 3> floors;
    ShapeHandle plate;
};

void test_floor_shows_the_sky(Floors& scene) {
    const auto clear = tiles(scene.look({}), false), clear_below = tiles(scene.look(0), true);
    const auto clear_rough = tiles(scene.look(1), true), clear_dull = tiles(scene.look(2), true);
    scene.painter.draw_clouds(true);
    const auto sky = tiles(scene.look({}), false), below = tiles(scene.look(0), true), of_shape = tiles(scene.look({}, true), true);
    const auto rough = tiles(scene.look(1), true), dull = tiles(scene.look(2), true);
    std::println("clouds change the sky by up to {:.1f}; polished floor and sky are up to {:.1f} apart, without clouds {:.1f}; a polished shape {:.1f}", most_apart(sky, clear), most_apart(below, sky), most_apart(clear_below, clear), most_apart(of_shape, sky));
    std::println("they change what a rough floor shows by up to {:.1f}, a dull one {:.1f}", most_apart(rough, clear_rough), most_apart(dull, clear_dull));
    CHECK(most_apart(sky, clear) > 30);  // or there would be nothing to see
    CHECK(most_apart(clear_below, clear) < 6);
    CHECK(most_apart(below, sky) < 6);
    CHECK(most_apart(of_shape, sky) < 6);
    CHECK(most_apart(rough, clear_rough) > 5 && most_apart(rough, clear_rough) < most_apart(sky, clear));
    CHECK(most_apart(dull, clear_dull) < 0.5);
    scene.painter.draw_clouds(false);
    CHECK(tiles(scene.look(0), true) == clear_below);  // and no trace is left
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    Floors scene(*card);
    test_floor_shows_the_sky(scene);
}
