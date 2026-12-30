// The graphics card's picture far from the middle of the world is the one near it: a shader has only floats, and those cannot tell
// one millimetre from the next out there. See far_test.cpp for all that needs no card.
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/far_scene.hpp"

using namespace engine;

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return 77;
    }
    keep_driver_loaded();
    constexpr int kWidth = 640, kHeight = 360;
    CardPainter first(*card, kWidth, kHeight, 1);
    const std::vector<far_scene::Picture> near = far_scene::pictures(first, kWidth, kHeight, {});
    // A little to the side the picture has to change, or this test would see nothing.
    far_scene::View beside = far_scene::kViews[0];
    beside.from.x += 0.2;
    beside.to.x += 0.2;
    CardPainter second(*card, kWidth, kHeight, 1);
    CHECK(far_scene::different(near[0].rgb, far_scene::pictures(second, kWidth, kHeight, {}, {&beside, 1})[0].rgb) > 100);
    for (const int away : far_scene::kAway) {
        CardPainter painter(*card, kWidth, kHeight, 1);
        const std::vector<far_scene::Picture> there = far_scene::pictures(painter, kWidth, kHeight, {away, 0, -away});
        for (std::size_t i = 0; i < near.size(); ++i) {
            const std::size_t wrong = far_scene::different(near[i].rgb, there[i].rgb);
            std::println("{:7} {:11} m away: {} pixels differ", far_scene::kViews[i].name, away, wrong);
            CHECK(wrong < 50);
        }
    }
    std::println("far away on the card: all good");
}
