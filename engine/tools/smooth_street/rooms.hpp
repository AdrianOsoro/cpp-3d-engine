// Pictures of what one sees behind glass: rooms, offices and shops, by day and with their lamps on. Each has eight times eight of them, all different, and a window shows one.
// And where puddles stand on a wet road.
#pragma once

#include "engine/tools/smooth_street/pictures.hpp"
#include "engine/view/surface_maps.hpp"
#include "engine/view/texture.hpp"

namespace street {

inline constexpr int kRoomsAcross = 8;  // and as many down

struct Lived {
    engine::Image seen, glows;  // by day; and the light that comes out in the evening
};
bool has_rooms(Cover cover);
Lived make_rooms(Cover cover);

inline constexpr float kPuddlesWide = 26;  // metres, until they come again
engine::NumberImage make_puddles();

}  // namespace street
