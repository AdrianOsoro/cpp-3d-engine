// Runs along a list of places as a player would, by turning the head and pressing keys.
#pragma once

#include <cstddef>
#include <span>

#include "engine/base/maths.hpp"
#include "engine/platform/actions.hpp"

namespace tools {

class Runner {
public:
    explicit Runner(std::span<const double> route) : route_(route) {}
    // False at the end of the route, or if it comes no closer.
    bool run(engine::Place eye, double yaw, double seconds, engine::Actions& actions);
    std::size_t reached() const { return next_ / 2; }

private:
    static constexpr double kPatience = 8;  // seconds without coming closer before someone on a --route gives up
    std::span<const double> route_;
    std::size_t next_ = 0;
    double closest_ = 1e9, waited_ = 0;
};

}  // namespace tools
