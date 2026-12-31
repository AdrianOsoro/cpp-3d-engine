// The shadows of shapes that stay (ShapeGroup::stays): they look as those that are drawn for each picture, but the card draws them once; and they go
// where the shape goes as soon as its number changes.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 300;
constexpr Place kFar{20'480, 30, -10'240};
using Picture = std::vector<std::uint8_t>;

class Yard {
public:
    explicit Yard(Card& card) : painter_(card, kWidth, kHeight, 1), floor_(painter_.keep_shape(rounded_box({20, 0.5F, 20}, 0.01F, 4))), box_(painter_.keep_shape(rounded_box({0.8F, 0.8F, 0.8F}, 0.05F, 4))) {
        painter_.draw_film(false);
        painter_.draw_shadows(ShadowQuality::normal);
    }
    // `stays`: the number of the group; the eye goes `aside`.
    const CardNumbers& draw(double box_at, std::uint64_t stays, double aside = 0) {
        const Camera camera = Camera::looking(kFar + Vec3{static_cast<float>(aside), 7, 11}, kFar, 55, kWidth, kHeight);
        const std::array<ShapeThing, 1> floor{{{placement(Transform{kFar + Vec3{0, -0.5F, 0}, {}}, camera.eye), {}}}};
        const std::array<ShapeThing, 2> boxes{{{placement(Transform{kFar + Vec3{static_cast<float>(box_at), 2, 0}, {}}, camera.eye), {}}, {placement(Transform{kFar + Vec3{0, 1.5F, -4}, turn_about({0, 1, 0}, 0.6F)}, camera.eye), {}}}};
        const std::array<ShapeGroup, 2> groups{{{.shape = floor_, .things = floor, .stays = stays}, {.shape = box_, .things = boxes, .stays = stays}}};
        painter_.place_shapes(groups);
        painter_.draw(camera, {});
        return painter_.numbers();
    }
    Picture picture() { return painter_.rgb(); }

private:
    CardPainter painter_;
    ShapeHandle floor_, box_;
};

struct Apart {
    int pixels = 0;  // that anybody would tell apart
    int whole = 0;   // of those the ones in the middle of 5 x 5 such pixels: no soft edge is so wide, so there a shadow is missing or too much
};
Apart apart(const Picture& a, const Picture& b) {
    const auto differs = [&](int x, int y) {
        const std::size_t i = static_cast<std::size_t>(3 * (y * kWidth + x) + 1);
        return std::abs(a[i] - b[i]) > 24;
    };
    Apart out;
    for (int y = 2; y < kHeight - 2; ++y) {
        for (int x = 2; x < kWidth - 2; ++x) {
            int around = 0;
            for (int k = 0; k < 25; ++k) {
                around += differs(x + k % 5 - 2, y + k / 5 - 2) ? 1 : 0;
            }
            out.pixels += differs(x, y) ? 1 : 0;
            out.whole += around == 25 ? 1 : 0;
        }
    }
    return out;
}

void test_kept(Card& card) {
    Yard drawn_anew(card), kept(card);
    drawn_anew.draw(-2, 0), kept.draw(-2, 7);
    const Picture wanted = drawn_anew.picture();
    const Apart edges = apart(wanted, kept.picture());
    drawn_anew.draw(3, 0);
    const Apart moved = apart(wanted, drawn_anew.picture());
    std::println("kept or drawn anew: {} pixels differ, {} of them not at an edge; a box that moves changes {} and {}", edges.pixels, edges.whole, moved.pixels, moved.whole);
    CHECK(moved.whole > 3000);  // or this would show nothing
    CHECK(edges.whole == 0);  // the soft edges alone: the maps of the land are half as fine

    for (int i = 0; i < 10; ++i) {
        kept.draw(-2, 7);
    }
    const CardNumbers& numbers = kept.draw(-2, 7);
    CHECK(numbers.shadow_maps == 0 && numbers.moving_shadow_maps == 0 && numbers.shadow_triangles == 0);
    CHECK(apart(wanted, kept.picture()).whole == 0);
}

void test_goes_along(Card& card) {
    Yard kept(card), wanted(card);
    kept.draw(-2, 7);
    for (int i = 0; i < 12; ++i) {  // one map after another
        kept.draw(3, 8);
    }
    wanted.draw(3, 0);
    CHECK(apart(wanted.picture(), kept.picture()).whole == 0);
    // And the eye may go where it likes: the maps follow it.
    for (int i = 0; i < 40; ++i) {
        kept.draw(3, 8, i * 0.2);
    }
    wanted.draw(3, 0, 39 * 0.2);
    CHECK(apart(wanted.picture(), kept.picture()).whole == 0);
    // One that moves among those that stay still throws its shadow at once.
    const CardNumbers& numbers = kept.draw(3, 0, 39 * 0.2);
    CHECK(numbers.moving_shadow_maps >= 1);
    CHECK(apart(wanted.picture(), kept.picture()).whole == 0);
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
    test_kept(*card);
    test_goes_along(*card);
}
