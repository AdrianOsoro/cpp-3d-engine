// A stick at rest does nothing, one that is right over does everything, and in between it goes evenly and without a jump, in all directions.
#include "engine/platform/stick.hpp"

#include <limits>
#include <numbers>

#include "engine/tests/check.hpp"

using namespace engine;

int main() {
    for (const float curve : {1.0F, 1.6F, 3.0F}) {
        const StickRules rules{.curve = curve};
        for (int direction = 0; direction < 16; ++direction) {
            const float angle = static_cast<float>(direction) * std::numbers::pi_v<float> / 8, x = std::cos(angle), y = std::sin(angle);
            const auto pushed = [&](float far) { return stick(far * x, far * y, rules); };
            const auto length = [&](float far) { return std::hypot(pushed(far).x, pushed(far).y); };
            CHECK(length(0) == 0 && length(0.149F) == 0 && length(0.16F) < 0.02F);
            CHECK(std::abs(length(0.975F) - 1) < 1e-5F && std::abs(length(1.4F) - 1) < 1e-5F);  // some sticks reach their corners
            float before = 0;
            for (int i = 0; i <= 200; ++i) {
                const float now = length(static_cast<float>(i) / 200);
                CHECK(now >= before - 1e-6F && now - before < 0.02F * curve);
                before = now;
            }
            const Stick half = pushed(0.5F);
            CHECK(std::abs(half.x * y - half.y * x) < 1e-6F && half.x * x + half.y * y > 0);  // the same way as the finger
        }
    }
    CHECK(stick(0.5F, 0, {.curve = 1.6F}).x < stick(0.5F, 0, {}).x);
    CHECK(stick(0.1F, 0.9F, {}).x > 0);  // a little to the side is not lost
    CHECK(stick(std::numeric_limits<float>::quiet_NaN(), 0, {}).x == 0 && stick(1, 0, {.rest = 1, .full = 0.5F}).x == 0);
}
