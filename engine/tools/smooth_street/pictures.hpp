// The pictures that the street wears, all worked out by program: colours and the relief that belongs to them. Each goes on to itself on all four sides, unless it says otherwise.
#pragma once

#include <array>
#include <cstdint>

#include "engine/view/coverings.hpp"

namespace street {

enum class Cover : std::uint8_t {
    plain,      // nearly even: paint, metal
    grainy,     // fine and dull: render, concrete
    courses,    // render with a groove every 42 cm, as on the station
    bricks,     // small and even, with narrow joints
    blocks,     // sandstone in courses of different height, each block of another shade
    rubble,     // rough dark stones
    slabs,      // sawn bluestone, laid in rows
    setts,      // small square stones of several colours
    asphalt,
    bed,        // old concrete with cracks and seams, between tram rails
    slates,
    seams,      // sheets of copper or tin with standing seams, and what the rain has done to them
    sheets,     // zinc in long thin sheets
    gravel,
    grass,
    bark,
    foliage,    // leaves with holes between them
    curtain,    // the glass of towers: panes, and frames between them
    flags,      // flat concrete paving
    tiles,      // small glazed tiles
    stained,    // coloured glass in lead
    dial,       // the face of a clock: once
    boards,     // the station's yellow boards: once
    streaks,    // what rain has carried down a wall, as a veil that lies over it: from its top to its foot once
    iron,       // a cover of cast iron
    rooms,      // these four are in rooms.cpp
    offices,
    shops,
    facade,
    count
};
inline constexpr std::size_t kCovers = static_cast<std::size_t>(Cover::count);

float metres_of(Cover cover);  // it covers so many metres each way
engine::Covering make(Cover cover);

// Soft spots, so many across and down, the same when it begins again. 0 to 1.
float spots(float u, float v, int across, int down, std::uint32_t kind);

}  // namespace street
