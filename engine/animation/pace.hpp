// How fast somebody has to go for the feet of a walk not to slide: measured from the movement itself, so that nobody has to type it in for each figure.
#pragma once

#include <cstdint>
#include <span>

#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"

namespace engine {

// Metres a second. `soles`: bones that lie just above the ground when somebody stands on them, such as ankles and toes. While both feet are in the air
// nothing counts. 0 of a movement in which they stand still. Takes memory: for when a figure is loaded.
float pace_of(const Skeleton& skeleton, const Clip& clip, std::span<const std::uint32_t> soles);

}  // namespace engine
