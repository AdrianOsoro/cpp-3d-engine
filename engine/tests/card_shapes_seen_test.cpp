// The graphics card draws only the shapes that are in view, and into a shadow map only those whose shadow may fall there. The picture stays the same to the
// last bit. And a shape may leave its shadow to a simpler one.
#include <array>
#include <cmath>
#include <memory>
#include <print>
#include <span>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77, kWidth = 320, kHeight = 200;
using Picture = std::vector<std::uint8_t>;

class Stage {
public:
    explicit Stage(Card& card) : painter_(card, kWidth, kHeight, 1), ball_(painter_.keep_shape(ball(24))), floor_(painter_.keep_shape(rounded_box({1, 1, 1}, 0.01F, 4))) { painter_.draw_shadows(ShadowQuality::normal); }

    // Balls of half a metre on a floor. Each is a group of `each`, so that some groups lie half in view.
    Picture take(const Camera& camera, std::span<const Place> balls, std::size_t each, bool apart = false) {
        const ShapeThing floor{sized(placement({{0, -1, 0}, {}}, camera.eye), {300, 1, 300}), {.red = 0.5F, .green = 0.5F, .blue = 0.5F}};
        std::vector<ShapeThing> things;
        for (const Place& at : balls) {
            things.push_back({sized(placement({at, {}}, camera.eye), {0.5F, 0.5F, 0.5F}), {.red = 0.7F, .green = 0.2F, .blue = 0.1F}});
        }
        std::vector<ShapeGroup> groups{{.shape = floor_, .things = {&floor, 1}}};
        for (std::size_t from = 0; from < things.size(); from += each) {
            const std::span<const ShapeThing> some = std::span(things).subspan(from, std::min(each, things.size() - from));
            groups.push_back({.shape = ball_, .things = some, .no_shadow = apart});
            if (apart) {
                groups.push_back({.shape = ball_, .things = some, .only_shadow = true});
            }
        }
        painter_.place_shapes(groups);
        painter_.draw(camera, {});
        return painter_.rgb();
    }
    CardNumbers numbers() const { return painter_.numbers(); }

private:
    CardPainter painter_;
    ShapeHandle ball_, floor_;
};

// All round the eye, and far.
std::vector<Place> scattered(int many) {
    Dice dice;
    std::vector<Place> out;
    for (int i = 0; i < many; ++i) {
        const double angle = dice.next(6283) * 0.001, far = 3 + dice.next(1000) * 0.06;
        out.push_back({far * std::cos(angle), 0.5 + dice.next(400) * 0.01, far * std::sin(angle)});
    }
    return out;
}

void test(Card& card) {
    Stage stage(card);
    const std::vector<Place> balls = scattered(400);
    for (const double turn : {0.0, 1.1, 2.7, 4.4}) {
        const Camera camera = Camera::looking({0, 2, 0}, {10 * std::cos(turn), 1, 10 * std::sin(turn)}, 60, kWidth, kHeight);
        // One group of all is either drawn in runs or not at all, one for each ball leaves out most.
        const Picture together = stage.take(camera, balls, balls.size());
        const CardNumbers numbers = stage.numbers();
        const Picture alone = stage.take(camera, balls, 1), apart = stage.take(camera, balls, 7, true);
        const std::size_t whole = ball(24).triangles.size() / 3 * balls.size();
        std::println("of {} triangles {} are drawn for the picture, and {} for the maps of shadows", whole, numbers.triangles, numbers.shadow_triangles);
        CHECK(numbers.triangles > whole / 20 && numbers.triangles < whole / 2);
        CHECK(numbers.shadow_triangles < 2 * whole);  // there are three maps
        CHECK(together == alone);
        CHECK(together == apart);
    }
}

// What stands behind the eye is not drawn, and its shadow is.
void test_shadow_from_behind(Card& card) {
    Stage stage(card);
    const Vec3 sun = afternoon().to_sun;
    const Camera camera = Camera::looking({0, 2, 0}, {-10.0 * static_cast<double>(sun.x), 0, -10.0 * static_cast<double>(sun.z)}, 60, kWidth, kHeight);
    const double back = 6 / static_cast<double>(sun.y);  // its shadow falls 4 m before the eye
    const double level = std::hypot(sun.x, sun.z);
    const Place behind{(static_cast<double>(sun.x) * back) - 4 * static_cast<double>(sun.x) / level, 6, (static_cast<double>(sun.z) * back) - 4 * static_cast<double>(sun.z) / level};
    const Picture empty = stage.take(camera, {}, 1);
    const std::size_t of_floor = stage.numbers().triangles;
    const Picture with = stage.take(camera, {&behind, 1}, 1);
    int darker = 0;
    for (std::size_t i = 0; i < with.size(); i += 3) {
        darker += with[i] + 20 < empty[i] ? 1 : 0;
    }
    std::println("a ball behind the eye darkens {} pixels before it", darker);
    CHECK(darker > 100 && stage.numbers().triangles == of_floor);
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
    test(*card);
    test_shadow_from_behind(*card);
}
