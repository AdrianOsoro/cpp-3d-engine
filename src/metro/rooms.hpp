// Furniture. Every room is a Kit whose front is the wall with the door.
#pragma once

#include <cstdint>

#include "metro/kit.hpp"

namespace metro {

enum class RoomKind : std::uint8_t {
    desks, meeting, lounge, canteen, home, classroom, science, bookcases, ward, surgery, waiting, hotel, cell, office, store,
    grocer, bakery, books, clothes, cafe, florist, electronics, furniture, toys, pharmacy, gym, dormitory, locker,
    bedroom, living, bath
};
inline constexpr RoomKind kShops[]{RoomKind::grocer, RoomKind::bakery, RoomKind::books, RoomKind::clothes, RoomKind::cafe, RoomKind::florist,
                                   RoomKind::electronics, RoomKind::furniture, RoomKind::toys, RoomKind::pharmacy};

// Furnishes a room, leaving the row by the door and a line straight in from it free to walk.
void fit_room(const Kit& room, RoomKind kind, int door, std::uint64_t seed);
// Rooms that serve people have a counter across them, open in line with the door, with goods on view. Whoever works there
// stands at the spot "work: <kind>" behind it, and customers at "queue: <kind>" in front.
std::string_view name_of(RoomKind kind);
// The colour a shop paints its sign and awning.
std::string_view colour_of(RoomKind shop);

}  // namespace metro
