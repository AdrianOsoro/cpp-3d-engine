// What stands along motorways: low concrete barriers at their edges and the frames over them with the road's name and route.
#pragma once

#include "real/ground.hpp"

namespace real {

inline constexpr float kSoundWall = 8;  // from the edge of a freeway to its sound wall; low bushes grow in between

void dress_freeways(World& world, const Ground& ground);

}  // namespace real
