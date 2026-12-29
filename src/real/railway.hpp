// What trains need of the finished world: a clear way, and platforms at the height of their doors.
#pragma once

#include "core/world.hpp"
#include "real/ground.hpp"

namespace real {

// Nothing stands nearer to the middle of a track than this, from the top of the rails to so many blocks above them.
inline constexpr double kTrainRoom = 1.9;
inline constexpr int kTrainHigh = 5;
// A platform lies so many blocks above the rails.
inline constexpr int kPlatformHigh = 1;

// The block that holds the rails, `at` so far along the course.
int rail_block(const Ground& ground, const Course& course, float at);

// Takes away what others have put in the way of trains, but no wires and their posts, and nothing that carries a street
// over the track. Then lays the platforms that the map draws; the tracks stay as they are.
void clear_railway(World& world, const Ground& ground);

}  // namespace real
