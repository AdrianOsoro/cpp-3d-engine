#include "engine/rigid/vehicles/gearbox.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine::rigid {

namespace {

constexpr float kPerMinute = 30 / std::numbers::pi_v<float>;  // revolutions a minute for each radian a second
constexpr float kUp = 0.93f, kDown = 0.6f;                    // of the most revolutions: when it changes up, and what a lower gear may reach

}  // namespace

float motor_turning(const MotorPlan& plan, float revolutions) {
    if (revolutions >= plan.most) {
        return 0;
    }
    const float off = (revolutions - plan.best) / plan.best;
    return plan.turning * std::max(1 - 0.6f * off * off, 0.0f);
}

float Gearbox::drive(float wheels, float rolls, float gas, bool backwards, float seconds) {
    if (backwards != (gear_ < 0)) {
        gear_ = backwards ? -1 : 1;
        changing_ = plan_.changes;
    }
    changing_ = std::max(changing_ - seconds, 0.0f);
    if (gear_ > 0 && changing_ == 0) {
        const auto at = [&](int gear) { return std::abs(rolls) * plan_.gears[static_cast<std::size_t>(gear - 1)] * plan_.last * kPerMinute; };
        if (gear_ < static_cast<int>(plan_.gears.size()) && at(gear_) > kUp * plan_.most) {
            ++gear_, changing_ = plan_.changes;
        } else if (gear_ > 1 && at(gear_ - 1) < kDown * plan_.most) {
            --gear_, changing_ = plan_.changes;
        }
    }
    const float turns = wheels * ratio() * kPerMinute;
    // From a standstill the clutch slips, so that the motor may turn faster than the wheels ask for.
    revs_ = std::max(turns, plan_.idle + gas * (plan_.best * 0.7f - plan_.idle));
    if (changing_ > 0) {
        return 0;
    }
    const float drags = std::clamp(turns / plan_.most, -1.0f, 1.0f) * plan_.brakes * plan_.turning;
    return ratio() * (gas * motor_turning(plan_, revs_) - (1 - gas) * drags);
}

}  // namespace engine::rigid
