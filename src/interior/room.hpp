// Lays out furniture in one room. Doors, openings and windows are read from the blocks round it, so a room is only
// told where it is and what it is for.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "interior/blocks.hpp"
#include "interior/cells.hpp"
#include "interior/taste.hpp"

namespace interior {

enum class Purpose : std::uint8_t {
    // homes
    hall, living, living_kitchen, studio, kitchen, dining, bedroom, child, guest, bath, toilet, study, dressing, laundry, storage, music, home_gym, corridor, garage,
    // work
    open_office, meeting, boss, office_kitchen, server, reception, lounge, print_room,
    // guests
    hotel_room, suite,
    // villages and old towns
    cottage, hearth_kitchen, parlour, chamber, smithy, carpentry, weaving, pottery, bakery, cobbler, apothecary, old_shop, tavern, old_study, storehouse, attic, cellar
};

struct Room {
    int x0, z0, x1, z1;         // cells inside its walls, both ends included; at most 64 by 64
    int floor;                  // height of the floor block; people stand on the one above
    int height;                 // from this floor block to the block over the room
    Purpose purpose;
    const Cells* shape = nullptr;       // counted from x0, z0; the whole rectangle if there is none
    std::vector<Vec3> keep_clear{};     // cells that must stay free besides those before doors
    bool own_walls = false;             // its walls of the taste's partition block may be hung with pictures
};

struct Furnished {
    Vec3 stand;      // where one can stand, just inside the first door
    int pieces = 0;
    bool open = true;  // every free cell can be walked to from every door
};

// Turns the words of a taste into blocks: $w wood, $v dark wood, $c cloth, $d second cloth, $k and $K counter, $t lamp;
// $i towards the wall a piece stands against, $o away from it, $l and $r to its left and right.
class Wording {
public:
    explicit Wording(World& world) : world_(&world) {}
    // `text` must be a string that lives for ever, such as a literal: its address is remembered.
    BlockId block(const char* text, const Taste& taste, Dir in, bool mirrored);

private:
    struct Known {
        const char* text;
        std::uint64_t what;
        BlockId id;
    };
    World* world_;
    std::vector<Known> table_ = std::vector<Known>(4096, Known{nullptr, 0, 0});
};

Furnished furnish_room(Blocks& blocks, Wording& wording, const Room& room, const Taste& taste, std::uint64_t seed);

}  // namespace interior
