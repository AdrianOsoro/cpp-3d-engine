// The light of a grid of probes as a graphics card reads it: a stack of pictures, all ready to be sent. Making it takes longer than sending it, so whoever works the light
// out makes it too, and no picture waits for that. shaders/probes.glsl reads it.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine/view/light_probes.hpp"

namespace engine {

struct ProbePicture {
    using Half = _Float16;  // as std::float16_t, which clang does not have

    explicit ProbePicture(const LightProbes& light);  // throws std::invalid_argument if there are no probes

    ProbeBox box, wide;  // `wide` has counts of 0 if there is no coarse grid
    std::array<std::uint32_t, 3> size{};  // across, down, and how many pictures
    std::vector<Half> numbers;  // four for each point
};

}  // namespace engine
