// What a mirror shows of a wall behind the eye, against what is known exactly: a lamp on that wall has its mirror image as far behind the mirror as it hangs
// before it, so each eye sees it where the line to that image goes through the mirror.
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77, kWidth = 480, kHeight = 300;
using Picture = std::vector<std::uint8_t>;
constexpr Place kLow{-6, -4, -5}, kHigh{6, 4, 7};  // of the room. Its mirror hangs at z = -4, the lamp on the wall at z = 7

struct Stage {
    explicit Stage(Card& card) : painter(card, kWidth, kHeight, 1), box(painter.keep_shape(rounded_box({1, 1, 1}, 0.001F, 8))) { painter.draw_shadows(ShadowQuality::off); }
    Picture take(const Camera& camera, Place lamp, float rough = 0.02F, bool surrounds = true) {
        const auto at = [&](Place middle, Vec3 half) { return sized(placement({middle, {}}, camera.eye), half); };
        const std::array<ShapeThing, 1> mirror{{{at({0, 0, -4.05}, {5, 3.5F, 0.05F}), {.red = 1, .green = 1, .blue = 1, .rough = rough, .metal = 1}}}};
        const std::array<ShapeThing, 2> wall{{{at({0, 0, 7.05}, {6, 4, 0.05F}), {.red = 0.001F, .green = 0.001F, .blue = 0.001F}}, {at(lamp, {0.4F, 0.4F, 0.02F}), {.red = 0, .green = 0, .blue = 0, .shines = {0.8F, 0, 0}}}}};
        const std::array<ShapeGroup, 2> groups{{{.shape = box, .things = mirror}, {.shape = box, .things = wall, .surrounds = surrounds}}};
        painter.place_shapes(groups);
        painter.draw(camera, {});
        return painter.rgb();
    }
    CardPainter painter;
    ShapeHandle box;
};

struct Red {
    double x = 0, y = 0;
    int points = 0;
};
Red red_in(const Picture& picture) {
    Red out;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const std::size_t i = static_cast<std::size_t>(y * kWidth + x) * 3;
            if (picture[i] > 90 && picture[i] > 2 * picture[i + 1]) {
                out.x += x, out.y += y, ++out.points;
            }
        }
    }
    out.x /= std::max(out.points, 1), out.y /= std::max(out.points, 1);
    return out;
}

void test_where_it_hangs(Card& card) {
    Stage stage(card);
    for (const Place from : {Place{0, 0, 1}, Place{2, -1, 0}}) {
        for (const Place eye : {Place{0, 0, 3}, {1.5, 0.5, 2}, {-2, -1, 1}}) {
            for (const Place lamp : {Place{1, 1, 6.99}, {-1.5, 0.3, 6.99}}) {
                stage.painter.mirror_around({});  // so that all six sides are drawn anew
                stage.painter.mirror_around(MirrorBox{.from = from, .low = kLow, .high = kHigh});
                const Camera camera = Camera::looking(eye, {0, 0, -4}, 80, kWidth, kHeight);
                const Red red = red_in(stage.take(camera, lamp));
                const Vec3 image = Place{lamp.x, lamp.y, -8 - lamp.z} - eye;  // in the mirror's front, at z = -4
                const float deep = dot(image, camera.forward);
                const double x = kWidth * (0.5 + 0.5 * dot(image, camera.right) / deep / camera.half_width), y = kHeight * (0.5 - 0.5 * dot(image, camera.up) / deep / camera.half_height);
                std::println("the lamp's image: {} points at {:.1f}, {:.1f}; it should be at {:.1f}, {:.1f}", red.points, red.x, red.y, x, y);
                CHECK(red.points > 60 && std::abs(red.x - x) < 2.5 && std::abs(red.y - y) < 2.5);
            }
        }
    }
}

void test_only_if_wanted(Card& card) {
    Stage stage(card);
    const Camera camera = Camera::looking({0, 0, 3}, {0, 0, -4}, 80, kWidth, kHeight);
    const Place lamp{1, 1, 6.99};
    const Picture sky = stage.take(camera, lamp);
    CHECK(red_in(sky).points == 0);
    const MirrorBox room{.from = {0, 0, 1}, .low = kLow, .high = kHigh};
    stage.painter.mirror_around(room);
    CHECK(red_in(stage.take(camera, lamp)).points > 60);
    CHECK(red_in(stage.take(camera, lamp, 0.5F)).points == 0);  // a rough one spreads it over everything
    stage.painter.mirror_around(MirrorBox{.from = {0, 0, 1}, .low = {-6, -4, 1}, .high = kHigh});
    CHECK(stage.take(camera, lamp) == sky);  // the mirror hangs outside of this box
    stage.painter.mirror_around({}), stage.painter.mirror_around(room);
    CHECK(stage.take(camera, lamp, 0.02F, false) == sky);  // nothing surrounds it, so the sky is all there is
    stage.painter.mirror_around({});
    CHECK(stage.take(camera, lamp) == sky);
}

// The sides are drawn one after another, one for each picture: after six at most a lamp that has moved is mirrored where it is.
void test_what_moves(Card& card) {
    Stage stage(card);
    stage.painter.mirror_around(MirrorBox{.from = {0, 0, 1}, .low = kLow, .high = kHigh});
    const Camera camera = Camera::looking({0, 0, 3}, {0, 0, -4}, 80, kWidth, kHeight);
    const double before = red_in(stage.take(camera, {-1.5, 0, 6.99})).x;
    for (int i = 0; i < 5; ++i) {
        static_cast<void>(stage.take(camera, {1.5, 0, 6.99}));
    }
    const double after = red_in(stage.take(camera, {1.5, 0, 6.99})).x;
    std::println("the lamp has moved to the right, and its image from {:.0f} to {:.0f}", before, after);
    CHECK(before < kWidth / 2.0 - 20 && after > kWidth / 2.0 + 20);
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
    test_where_it_hangs(*card);
    test_only_if_wanted(*card);
    test_what_moves(*card);
}
