// Tight curves on the graphics card: a shiny thing of a few pixels is as bright wherever it stands between the pixels, so it does not sparkle when it or the
// eye moves; and a large one mirrors the sun as sharply as ever.
#include <algorithm>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77, kWidth = 160, kHeight = 120, kPlaces = 8;  // so many places within a pixel, each way
using Picture = std::vector<std::uint8_t>;

class Stage {
public:
    explicit Stage(Card& card) : painter_(card, kWidth, kHeight, 1), ball_(painter_.keep_shape(ball(64))) {
        painter_.draw_film(false);
        Daylight day = afternoon();
        day.exposure = 0.03F;  // what is mirrored stays below white
        painter_.use_daylight(day);
    }
    Picture take(float radius, const Surface& surface, bool calm, float right = 0, float down = 0) {
        const ShapeThing thing{sized(placement({{0, 2, 0}, {}}, camera_.eye), {radius, radius, radius}), surface};
        const ShapeGroup group{ball_, {&thing, 1}};
        painter_.calm_curves(calm);
        painter_.shift_scene(right, down);
        painter_.place_shapes({&group, 1});
        painter_.draw(camera_, {});
        return painter_.rgb();
    }

private:
    CardPainter painter_;
    Camera camera_ = Camera::looking({4, 6, 9}, {0, 2, 0}, 40, kWidth, kHeight);
    ShapeHandle ball_;
};

struct Range {
    double least = 1e9, most = 0, mean = 0;
    double sparkle() const { return (most - least) / mean; }
};
// What the few pixels in the middle mirror, for all places within a pixel: their light, less that of the same ball when it is black and dull.
Range light_of_small(Stage& stage, const Surface& surface, bool calm) {
    Range out;
    for (int i = 0; i < kPlaces * kPlaces; ++i) {
        const float right = static_cast<float>(i % kPlaces) / kPlaces, down = static_cast<float>(i / kPlaces) / kPlaces;
        const Picture picture = stage.take(0.2F, surface, calm, right, down), dull = stage.take(0.2F, {.red = 0, .green = 0, .blue = 0}, calm, right, down);
        double light = 0;
        for (int y = kHeight / 2 - 5; y < kHeight / 2 + 5; ++y) {
            for (int x = kWidth / 2 - 5; x < kWidth / 2 + 5; ++x) {
                const std::size_t at = 3 * static_cast<std::size_t>(y * kWidth + x);
                light += picture[at] + picture[at + 1] + picture[at + 2] - dull[at] - dull[at + 1] - dull[at + 2];
            }
        }
        out.least = std::min(out.least, light), out.most = std::max(out.most, light), out.mean += light / (kPlaces * kPlaces);
    }
    return out;
}
int brightest(const Picture& picture) { return *std::ranges::max_element(picture); }

void test(Card& card, const char* name, const Surface& surface) {
    Stage stage(card);
    const Range before = light_of_small(stage, surface, false), now = light_of_small(stage, surface, true);
    const int sharp = brightest(stage.take(2, surface, false)), still = brightest(stage.take(2, surface, true));
    std::println("{}: a small ball changes by {:.1f} % within a pixel, and by {:.1f} % when it is not calmed; the sun in a large one is {} bright, and {}", name, 100 * now.sparkle(), 100 * before.sparkle(), still, sharp);
    CHECK(now.sparkle() < 0.5 * before.sparkle());
    CHECK(still >= sharp - 10);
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
    test(*card, "varnish", {.red = 0.02F, .green = 0.02F, .blue = 0.02F, .rough = 0.9F, .varnish = 1});
    test(*card, "chrome", {.red = 0.6F, .green = 0.6F, .blue = 0.6F, .rough = 0.1F, .metal = 1});
}
