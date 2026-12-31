#include "engine/tools/lab/car_facts.hpp"

#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace lab {

using namespace engine;

CarFacts read_car_facts(const std::string& text) {
    CarFacts out;
    std::istringstream in(text);
    std::string word;
    std::size_t wheels = 0;
    bool boxed = false;
    while (in >> word) {
        if (word == "box") {
            in >> out.low.x >> out.low.y >> out.low.z >> out.high.x >> out.high.y >> out.high.z;
            boxed = true;
        } else if (word == "wheel" && wheels < 4) {
            rigid::WheelPlan& wheel = out.wheels[wheels++];
            in >> wheel.at.x >> wheel.at.y >> wheel.at.z >> wheel.radius >> wheel.wide;
        } else if (word == "mass") {
            in >> out.mass;
        } else {
            throw std::runtime_error("a car says '" + word + "', which nobody understands");
        }
        if (!in) {
            throw std::runtime_error("a car says '" + word + "' and then no number");
        }
    }
    const Vec3 size = out.high - out.low;
    if (!boxed || wheels != 4 || !(out.mass > 100) || !(std::min({size.x, size.y, size.z}) > 0.3F) || !(std::max({size.x, size.y, size.z}) < 40) || std::ranges::any_of(out.wheels, [](const rigid::WheelPlan& w) { return !(w.radius > 0.1F && w.radius < 2 && w.wide > 0.05F && w.wide < 2); })) {
        throw std::runtime_error("a car needs a box, four wheels and a mass that can be");
    }
    return out;
}

}  // namespace lab
