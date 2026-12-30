// What a push of a gamepad's stick means.
#pragma once

#include <algorithm>
#include <cmath>

namespace engine {

struct StickRules {
    float rest = 0.15F;   // up to here it counts as let go: a stick at rest is never quite in the middle
    float full = 0.97F;   // from here on it is right over: a worn one does not reach its edge any more
    float curve = 1;      // above 1 a small push does less than its share, for a finer aim. Right over stays right over
};

struct Stick {
    float x = 0, y = 0;  // together never longer than 1
};

// The same in every direction, because the length of the push is what counts, not x and y each for itself: a stick that is pushed
// a little to the side while it goes ahead does not lose the little.
inline Stick stick(float x, float y, const StickRules& rules) {
    const float length = std::hypot(x, y);
    if (!(length > rules.rest)) {
        return {};
    }
    const float share = std::min(1.0F, (length - rules.rest) / std::max(rules.full - rules.rest, 0.01F));
    const float to = (rules.curve == 1 ? share : std::pow(share, rules.curve)) / length;
    return {x * to, y * to};
}

}  // namespace engine
