// How the viewer asks for its pictures: the same in its window, for a file, and in the test that compares them with those of a CardPainter.
#pragma once

#include <cstdint>
#include <vector>

#include "engine/card/card_renderer.hpp"

namespace viewer {

inline constexpr engine::CardLook kLook{.shadows = engine::ShadowQuality::normal, .occlusion = true, .mirrors = true, .glow = true};
inline constexpr int kSettled = 70;  // pictures of the same: smoothed over time it stands still after 64 (card/time_smoother.cpp)

// Three bytes a pixel, once nothing in it changes any more.
inline std::vector<std::uint8_t> settled_picture(engine::CardRenderer& renderer, const engine::Snapshot& snapshot, const engine::View& view, bool smooth) {
    renderer.smooth_over_time(smooth);
    renderer.look(view.id, kLook);
    for (int i = 0; i < (smooth ? kSettled : 1); ++i) {
        renderer.draw(snapshot, {&view, 1});
    }
    return renderer.rgb(view.id);
}

}  // namespace viewer
