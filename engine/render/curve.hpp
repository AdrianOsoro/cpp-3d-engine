// A curve that goes through all of a box (Morton's): what is near each other on it is near each other in space, and mostly the other way round.
#pragma once

#include <algorithm>
#include <cstdint>

#include "engine/render/exact.hpp"

namespace engine {

// Where on it a place lies, each of whose numbers is from 0 to 1; what is beyond counts as the end.
constexpr std::uint64_t place_on_curve(Exact3 at) {
    constexpr double kSteps = (1 << 21) - 1;
    const auto spread = [kSteps](double part) {  // every bit of 21 with two free ones behind it
        auto v = static_cast<std::uint64_t>(std::clamp(part * kSteps, 0.0, kSteps));
        v = (v | v << 32) & 0x1f00000000ffffU;
        v = (v | v << 16) & 0x1f0000ff0000ffU;
        v = (v | v << 8) & 0x100f00f00f00f00fU;
        v = (v | v << 4) & 0x10c30c30c30c30c3U;
        return (v | v << 2) & 0x1249249249249249U;
    };
    return spread(at.x) | spread(at.y) << 1 | spread(at.z) << 2;
}

}  // namespace engine
