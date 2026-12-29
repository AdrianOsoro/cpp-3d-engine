// Which closed rooms have to be drawn: those near the eye, those behind a window that is near, and whatever one can see from
// there, room after room. All others stay shut, and their windows are drawn as solid dark glass.
#pragma once

#include <cstdint>
#include <span>

#include "engine/base/ints.hpp"
#include "engine/base/maths.hpp"

namespace engine {

struct RoomSection {
    Int3 section;                 // of level 0
    std::uint8_t open_sides = 0;  // Mesh::open_sides
    float distance = 0;           // from the eye to its nearest point
    bool open = false;            // the answer
};

// `sections` are those in view that have rooms, also if nothing stands in them. Rooms nearer than `near` metres are open.
void open_rooms(std::span<RoomSection> sections, Place eye, double near);

}  // namespace engine
