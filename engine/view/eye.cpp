#include "engine/view/eye.hpp"

#include <algorithm>
#include <cmath>

namespace engine {

float eye_wants(const EyeRules& eye, float middle) { return std::clamp(std::pow(eye.usual / std::max(middle, 1e-6F), eye.follows), eye.narrowest, eye.widest); }

float eye_after(const EyeRules& eye, float now, float wanted, float seconds) {
    const float share = 1 - std::exp(-seconds / (wanted > now ? eye.opens_in : eye.closes_in));
    return now * std::pow(wanted / now, share);  // steps of brightness are ratios
}

}  // namespace engine
