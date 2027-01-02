#include "engine/rigid/vehicles/tyre.hpp"

#include <algorithm>
#include <cmath>

#include "engine/base/trig.hpp"

namespace engine::rigid {

namespace {

constexpr float kFalls = 1.4f, kRises = 17.3f;  // the formula's C and B
constexpr float kCreeps = 0.05f;                // metres a second: slower than that a wheel counts as rolling so fast, or nothing would hold one that stands
constexpr int kLooks = 30;
constexpr float kExact = 1e-4f;                 // of the push

}  // namespace

float tyre_holds(float slip) { return trig::sin(kFalls * trig::atan(kRises * slip)); }

Pull tyre_pull(const Tread& tread, float most, float rolls) {
    if (most <= 0 || (tread.along == 0 && tread.across == 0)) {
        return {};
    }
    const float speed = std::max(std::abs(rolls), kCreeps);
    // The tyre leaves `slack` metres a second for each newton second that it pushes. The more it leaves the less stiff it is, and the less stiff it is
    // the more it leaves: so there is one number that fits, between that of no slip at all and that of a tyre which does nothing.
    const auto left = [&](float slack) { return Pull{.along = tread.along * slack / (slack + tread.along_gives), .across = tread.across * slack / (slack + tread.across_gives)}; };
    const auto slack_of = [&](Pull still) {
        const float slides = std::max(std::sqrt(still.along * still.along + still.across * still.across), 1e-9f);
        return slides / (most * tyre_holds(slides / speed));
    };
    float low = speed / (most * kFalls * kRises), high = slack_of({tread.along, tread.across}), slack = low;
    float at_low = slack_of(left(low)) - low, at_high = slack_of(left(high)) - high;
    // False position, where the end that stays twice counts half ("Illinois"): 5 looks at the curve instead of the 24 that halving takes.
    int stayed = 0, looks = 0;
    float now = at_high - at_low;
    for (; looks < kLooks && at_low - at_high > kExact * high; ++looks) {
        slack = (low * at_high - high * at_low) / (at_high - at_low);
        now = slack_of(left(slack)) - slack;
        if (std::abs(now) < kExact * slack) {
            break;
        }
        if (now > 0) {
            low = slack, at_low = now, at_high *= stayed > 0 ? 0.5f : 1.0f, stayed = 1;
        } else {
            high = slack, at_high = now, at_low *= stayed < 0 ? 0.5f : 1.0f, stayed = -1;
        }
    }
    const Pull still = left(slack);
    const float wrong = !std::isfinite(still.along) || !std::isfinite(still.across) ? 1 : looks < kLooks ? 0 : std::abs(now) / slack;  // of numbers that are none all is wrong
    return {still.along / slack, still.across / slack, wrong};
}

}  // namespace engine::rigid
