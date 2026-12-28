// Divides storeys into flats, offices or hotel rooms, and those into rooms with walls and doors, then has every room
// furnished. A plan is found by trying many random divisions and keeping the one that people would rather live in.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include "interior/room.hpp"

namespace interior {

enum class Use : std::uint8_t { flats, penthouse, offices, hotel };

// An empty storey: floor, outer walls with their windows and balcony doors, and the stairs stand already.
struct Storey {
    int floor;                       // height of the floor block
    int height;                      // from this floor block to the next
    int start_x, start_z;            // the cell before the stairs' door
    int core_x0, core_z0, core_x1, core_z1;  // the stairs with their walls
    int number = 1;                  // which floor it is; floors of one building take turns with a few plans
    bool first = false;              // where visitors arrive: offices have their reception here
};

struct PlannedRoom {
    Purpose purpose;
    Vec3 stand;       // a free cell in it, at the height of one's feet
    int unit;         // the flat or hotel room it belongs to, from 0; -1 for corridors and offices
    bool open;        // whether all of its free floor can be walked
};
// The wall beside every front door is left bare for a number.
struct FrontDoor {
    int x, y, z;      // lower half
    Dir out;          // towards the corridor
    int unit;
};
struct StoreyPlan {
    std::vector<PlannedRoom> rooms;
    std::vector<FrontDoor> front_doors;
};

// A room somebody asks for; areas count in proportion to each other.
struct RoomWish {
    Purpose purpose;
    double area;
};
// One floor of a house, whatever its outline.
struct HouseFloor {
    int floor, height;
    int start_x, start_z;            // where one enters it: inside the front door, or at the head of the stairs
    std::vector<RoomWish> rooms;
    std::vector<Vec3> open_way{};    // cells that need to stay free: the feet and heads of stairs, the front of a hearth
    bool under_roof = false;         // walls then run on up to the rafters
    double hall = 0;                 // how likely it is to have a landing or a hall of its own
};

namespace detail {
struct Layout;
struct Sheet;
}

class Planner {
public:
    Planner(World& world, Manner manner, Wealth wealth, std::uint64_t seed);
    ~Planner();
    Planner(const Planner&) = delete;
    Planner& operator=(const Planner&) = delete;

    StoreyPlan plan_storey(const Storey& storey, Use use);
    // Divides one closed room that already has its door, given by the cell just inside it: a hotel room gets a bath, a
    // larger space becomes a whole flat.
    StoreyPlan plan_home(int floor, int height, int inside_x, int inside_z, Use use, std::uint64_t salt);

    // Divides a floor among the rooms that are asked for, or fewer if they do not fit.
    StoreyPlan plan_floor(const HouseFloor& house, const Taste& taste, std::uint64_t salt);

    Blocks& blocks() { return blocks_; }
    Wording& wording() { return wording_; }

private:
    struct Finish {
        const Taste* taste = nullptr;  // in place of the building's own
        const std::vector<Vec3>* keep_clear = nullptr;
        bool under_roof = false;
    };
    StoreyPlan build(const detail::Sheet& sheet, const detail::Layout& layout, int floor, int height, Use use, std::uint64_t salt, const Finish& finish);

    World& world_;
    Blocks blocks_;
    Wording wording_;
    Manner manner_;
    Wealth wealth_;
    std::uint64_t seed_;
    std::map<std::uint64_t, std::unique_ptr<detail::Layout>> known_;  // plans by the shape they were made for
};

}  // namespace interior
