// The card refuses what a shape with bones asks for, once at every single call: the picture is called off with an error, and the next one is right.
#include <memory>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/refusing_card.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested

Shape two_bones(int parts) {
    Shape out = capsule(0.4F, 1, parts);
    for (const ShapeCorner& corner : out.corners) {
        out.skin.push_back(corner.at.y > 0 ? SkinCorner{.bones = {1, 0, 0, 0}, .shares = {255, 0, 0, 0}} : SkinCorner{.bones = {0, 1, 0, 0}, .shares = {200, 55, 0, 0}});
    }
    return out;
}

void test(Card& card) {
    const Camera camera = Camera::looking({2, 3, 6}, {0, 0, 0}, 55, 160, 100);
    const std::vector<Placement> bones{placement(Transform{}, Place{}), placement(Transform{{0.3, 0.1, 0}, turn_about({0, 0, 1}, 0.4F)}, Place{})};
    const std::vector<ShapeThing> things{{placement(Transform{}, camera.eye), {0.7F, 0.5F, 0.3F}}};
    const std::vector<std::uint64_t> who{1};
    const auto draw = [&](CardPainter& painter, ShapeHandle shape) {
        const std::vector<ShapeGroup> groups{{.shape = shape, .things = things, .who = who, .bones = bones}};
        painter.place_shapes(groups);
        painter.draw(camera, {});
    };
    CardPainter first(card, 160, 100, 1);
    draw(first, first.keep_shape(two_bones(16)));
    const std::vector<std::uint8_t> right = first.rgb();
    int in_one = 0;
    for (int at = 0;; ++at) {  // the first picture with it makes its buffers
        CardPainter painter(card, 160, 100, 1);
        painter.draw(camera, {});
        ShapeHandle shape{};
        calls = 0, fail_at = at;
        const bool refused = throws<std::runtime_error>([&] { shape = painter.keep_shape(two_bones(16)), draw(painter, shape); });
        fail_at = -1;
        CHECK(refused || calls <= at);
        if (shape == ShapeHandle{}) {
            shape = painter.keep_shape(two_bones(16));
        }
        for (int again = 0; again < 3; ++again) {  // each of the two buffers
            draw(painter, shape);
            CHECK(painter.rgb() == right);
        }
        if (!refused) {
            in_one = calls;
            break;
        }
    }
    CHECK(in_one > 10);
    std::println("{} calls to keep a shape with bones and draw it, each refused once", in_one);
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
    test(*card);
}
