// How many pixels the scene is drawn with. The player's share, or what the time of a frame allows.
#pragma once

#include <algorithm>

#include "engine/base/frame_pace.hpp"
#include "engine/menu/settings.hpp"
#include "engine/view/auto_share.hpp"

namespace tools {

class Sharpness {
public:
    void next_step(engine::Settings& settings) const {  // 100 %, 77 %, ... 50 %, automatic, and from the start
        const auto lower = std::ranges::find_if(engine::kShares, [&](double one) { return one < settings.share; });
        settings.share = settings.share <= 0 ? 1 : lower == engine::kShares.end() ? 0 : *lower;
    }
    // `least`: seconds that a frame takes in any case, by the screen's beat or the player's limit
    double share(const engine::Settings& settings, const engine::FramePace::Frame& frame, double least) {
        if (settings.share > 0) {
            chooser_ = engine::AutoShare(kGoal);
            return settings.share;
        }
        chooser_.set_goal(std::max(kGoal, least));
        return frame.halted ? chooser_.share() : chooser_.next(frame.passed);  // a halt is no fault of the graphics card
    }

private:
    static constexpr double kGoal = 1.0 / 60;  // seconds a frame may take before "automatic" draws fewer pixels
    engine::AutoShare chooser_{kGoal};
};

}  // namespace tools
