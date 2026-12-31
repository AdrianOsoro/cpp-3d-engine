// What the physics has to know of a car that comes from a file.
#pragma once

#include <array>
#include <string>

#include "engine/base/maths.hpp"
#include "engine/rigid/vehicles/car.hpp"

namespace lab {

// The text that scripts/prepare_car.py writes. Places are from the middle between the axles, on the road; x right, y up, z back.
struct CarFacts {
    engine::Vec3 low, high;  // the box round the body
    std::array<engine::rigid::WheelPlan, 4> wheels;
    float mass = 0;  // kilos
};
CarFacts read_car_facts(const std::string& text);  // throws std::runtime_error if something is missing or cannot be

}  // namespace lab
