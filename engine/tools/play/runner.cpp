#include "engine/tools/play/runner.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace tools {

using namespace engine;

bool Runner::run(Place eye, double yaw, double seconds, Actions& actions) {
    while (next_ < route_.size()) {
        const double x = route_[next_] - eye.x, z = route_[next_ + 1] - eye.z, distance = std::hypot(x, z);
        if (distance > 1) {
            waited_ += seconds;
            if (distance < closest_ - 0.5) {
                waited_ = 0;
                closest_ = distance;
            }
            const double turn = std::remainder(std::atan2(x, -z) - yaw, 2 * std::numbers::pi);
            actions.turn_right = static_cast<float>(std::clamp(turn, -4 * seconds, 4 * seconds));
            actions.forward = std::abs(turn) < 0.5 ? 1 : 0;
            actions.held[static_cast<std::size_t>(Action::sprint)] = true;
            if (waited_ > 0.5) {  // round a post: some steps to one side, then further to the other
                actions.right = waited_ < 1.5 ? 1.0F : waited_ < 4 ? -1.0F : 1.0F;
                actions.held[static_cast<std::size_t>(Action::jump)] = true;
            }
            return waited_ < kPatience;
        }
        next_ += 2;
        closest_ = 1e9;
    }
    return false;
}

}  // namespace tools
