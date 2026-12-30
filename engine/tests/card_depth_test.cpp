// What lies behind stays behind, however far away: a small sheet hangs a hand's breadth in front of a large one, up to 8 km from the eye.
// Depths are kept as 32-bit floats that are 1 near the eye and 0 far away, so that the fine steps of small numbers lie where they are needed.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 320, kHeight = 200;
constexpr float kApart = 0.1F;  // metres between the two sheets

// Two metres each way round the middle, and looks towards +z.
Shape sheet() {
    Shape out;
    for (const Vec3 at : {Vec3{-1, -1, 0}, Vec3{1, -1, 0}, Vec3{1, 1, 0}, Vec3{-1, 1, 0}}) {
        out.corners.push_back({.at = at, .normal = {0, 0, 1}, .along = {1, 0, 0, 1}});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}

Surface shining(std::array<float, 3> colour) { return {.red = 0, .green = 0, .blue = 0, .shines = colour}; }

struct Seen {
    int near = 0, far = 0;  // points of the picture
};

// Both sheets are turned by `slant`, so that their depths change from point to point.
Seen look(CardPainter& painter, ShapeHandle shape, double away, float slant, bool near_first) {
    const Place middle{1000, 50, -2000};
    const Quat turn = turn_about(unit({0.3F, 1, 0}), slant);
    const Vec3 towards_eye = turned(turn, {0, 0, 1});
    const Camera camera = Camera::looking(middle + Vec3{0, 0, static_cast<float>(away)}, middle, 40, kWidth, kHeight);
    const float size = static_cast<float>(away) * 0.1F;
    std::vector<ShapeThing> things{{sized(placement(Transform{middle, turn}, camera.eye), Vec3{2, 2, 2} * size), shining({0, 0, 1})},
                                   {sized(placement(Transform{middle + towards_eye * kApart, turn}, camera.eye), Vec3{1, 1, 1} * size), shining({1, 0, 0})}};
    if (near_first) {
        std::ranges::reverse(things);
    }
    const std::vector<ShapeGroup> groups{{.shape = shape, .things = things}};
    painter.place_shapes(groups);
    painter.draw(camera, {});
    const std::vector<std::uint8_t> picture = painter.rgb();
    Seen out;
    for (std::size_t i = 0; i < picture.size(); i += 3) {
        // The small sheet reaches from the middle to a fifth of the picture's width; its edges are left out.
        const int x = static_cast<int>(i / 3) % kWidth - kWidth / 2, y = static_cast<int>(i / 3) / kWidth - kHeight / 2;
        if (std::abs(x) < 25 && std::abs(y) < 32) {
            ++(picture[i] > picture[i + 2] ? out.near : out.far);
        }
    }
    return out;
}

void test_far(Card& card) {
    Daylight clear = afternoon();
    clear.haze_metres = 1e9F;  // or nothing would be seen at that distance
    CardPainter painter(card, kWidth, kHeight, 1, clear);
    painter.draw_shadows(ShadowQuality::off);
    const ShapeHandle shape = painter.keep_shape(sheet());
    for (const double away : {10.0, 500.0, 2000.0, 8000.0}) {
        for (const float slant : {0.0F, 0.3F, 0.7F}) {
            for (const bool near_first : {false, true}) {
                const Seen seen = look(painter, shape, away, slant, near_first);
                if (seen.far != 0 || seen.near < 3000) {
                    std::println("{} m away, turned by {}: {} points of the near sheet, and {} where the far one shows through", away, slant, seen.near, seen.far);
                }
                CHECK(seen.far == 0 && seen.near > 3000);
            }
        }
    }
    // With ordinary depths, 24 bits from 0 at `nearest` to 1, the steps would be this wide out there.
    const double nearest = Camera{}.nearest, step = 8000.0 * 8000 / nearest / (1 << 24);
    std::println("{} cm apart are told apart 8 km away; ordinary depths would have steps of {:.0f} m there", kApart * 100, step);
    CHECK(step > 10);
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    test_far(*card);
}
