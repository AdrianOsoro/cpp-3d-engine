// An engine and the gears between it and the wheels. Only arithmetic: no world, no car.
#pragma once

#include <cstddef>
#include <utility>
#include <vector>

namespace engine::rigid {

struct MotorPlan {
    float turning = 250;                 // newton metres, at the revolutions where it is strongest
    float idle = 900, best = 4000, most = 6500;  // revolutions a minute
    float brakes = 0.25f;                // of `turning`, when it gets no fuel at the most revolutions
    std::vector<float> gears{3.6f, 2.1f, 1.45f, 1.05f, 0.8f};
    float back = 3.4f, last = 3.7f;      // the gear for driving backwards, and what comes after all of them
    float changes = 0.2f;                // seconds without force while it changes gear
};

// Changes gear by itself.
class Gearbox {
public:
    explicit Gearbox(MotorPlan plan) : plan_(std::move(plan)) {}

    // The turning, in newton metres, that reaches the wheels together. `wheels`: how fast they turn, in radians a second; `rolls`: how fast they would
    // if none of them slipped, for gears that do not hop when a wheel spins. `gas`: 0 to 1.
    float drive(float wheels, float rolls, float gas, bool backwards, float seconds);

    int gear() const { return gear_; }            // from 1; -1: backwards
    float revolutions() const { return revs_; }   // a minute

private:
    float ratio() const { return (gear_ < 0 ? -plan_.back : plan_.gears[static_cast<std::size_t>(gear_ - 1)]) * plan_.last; }

    MotorPlan plan_;
    int gear_ = 1;
    float revs_ = 0, changing_ = 0;
};

// Newton metres at full gas.
float motor_turning(const MotorPlan& plan, float revolutions);

}  // namespace engine::rigid
