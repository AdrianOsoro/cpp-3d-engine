// Someone with knees and elbows, for scenes in which people walk, climb and swim. Where hands and feet are comes from how far they have gone.
// They climb and swim, for which people.hpp has no movements yet.
#pragma once

#include <cstdint>

#include "engine/tools/lab/bodies.hpp"

namespace lab {

enum class Gait : std::uint8_t { walks, falls, climbs, swims };

struct Person {
    engine::Place feet;
    float height = 1.8F;       // lower: they crouch
    engine::Vec3 ahead{0, 0, 1};  // level, length 1
    Gait gait = Gait::walks;
    float gone = 0;            // metres so far: hands and feet go to and fro by it
    float fast = 0;            // metres a second: how wide the steps are
    engine::Colour shirt{230, 90, 75};
};
// Takes the numbers from `who` to `who` + 15.
void draw(Bodies& bodies, engine::Picture& picture, const Person& person, std::uint64_t who);

}  // namespace lab
