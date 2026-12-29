// The inside of a building of any outline: stairs, rooms with doors between them, lamps and furniture. A floor is planned
// once on its columns and can then be set down in many storeys.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "real/shape.hpp"

namespace real::built {

// Where a building's front runs: u along it, v into the building.
struct Axis {
    double ox = 0, oz = 0, tx = 1, tz = 0, ix = 0, iz = 1;
    double u(int x, int z) const { return (x + 0.5 - ox) * tx + (z + 0.5 - oz) * tz; }
    double v(int x, int z) const { return (x + 0.5 - ox) * ix + (z + 0.5 - oz) * iz; }
};

// Two flights side by side, square to the blocks. The flights of odd and even storeys take turns, so one arrives at the end
// where the next one starts, and heads stay clear whatever the height of a storey.
struct Stairs {
    bool any = false, walled = false, ladder = false;
    int x0 = 0, z0 = 0;       // the first cell of the first flight's landing
    Dir along = Dir::north, across = Dir::east;
    int length = 0;           // cells from landing to landing, both counted
    int x(int v, int lane) const { return x0 + dx(along) * v + dx(across) * lane; }
    int z(int v, int lane) const { return z0 + dz(along) * v + dz(across) * lane; }
    bool covers(int cx, int cz, int around = 0) const;  // the cells of the flights; around 1 with their walls
};
// `liking` says how good the middle of the stairs would be at a place; the best place that has room wins.
Stairs place_stairs(const Shape& shape, int tallest_storey, bool walled, const std::function<double(double, double)>& liking, const std::function<bool(int, int)>& allowed);
// `floors` are heights of the floor blocks counted from `base`; the last is the roof's. Where opens(k) is false the stairs
// pass through a storey without a door.
void build_stairs(World& world, const Stairs& stairs, int base, const std::vector<int>& floors, const std::string& wall, const std::string& step, const std::function<bool(int)>& opens);

enum class Use : std::uint8_t { empty, home_ground, home_upper, flats, hotel, office, lobby, shops, hall_shop, warehouse, church, school, parking, station, mall };

struct Unit {
    std::string name, trade;  // as the map gives them; may be empty
};
// The plan of a shopping centre: avenues that cross, and between them blocks of shops back to back, four in a row.
struct MallPlace {
    int key = 1;          // of the shop, or kAvenue
    double off = 0;       // along the front, from the shop's middle
    double deep = 0;      // from the shop's front
};
inline constexpr int kAvenue = 1;
inline constexpr double kMallShop = 12;
MallPlace mall_place(double u, double v);

struct Setup {
    Use use = Use::empty;
    Axis axis;
    double unit_width = 7;        // of a shop at the front
    std::vector<Unit> units;      // by their number along the front
    std::map<int, Unit> mall;     // by their key in a shopping centre
    bool platforms = false;  // in the open: benches, but no gates or machines
    std::vector<std::pair<int, int>> keep;  // columns that must stay free, such as those behind doors
    std::string partition = "white_concrete", wood = "oak";
    std::uint64_t seed = 0;
};

struct Thing {
    int x, z, h;  // above the floor block; kPartition for a wall up to the ceiling, kLintel for one over a door
    BlockId block;
};
inline constexpr int kPartition = 1000, kLintel = 1001;
struct Plan {
    std::vector<Thing> things;
    std::vector<std::pair<int, int>> lamps;
    bool hanging = false;  // lamps hang below the ceiling where there is room, instead of lying in it
    int rooms = 0;
};
Plan plan_floor(World& world, const Shape& shape, const Stairs& stairs, const Setup& setup);

std::string stair(const std::string& family, Dir up, bool upside_down = false);
std::string door(const std::string& wood, Dir facing, bool upper);

}  // namespace real::built
