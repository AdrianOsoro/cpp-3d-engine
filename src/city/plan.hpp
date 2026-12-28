// Where everything in the capital goes, decided before a single block is placed.
#pragma once

#include <cstdint>
#include <vector>

#include "core/world.hpp"
#include "terrain/land.hpp"

// One value for each column of a region.
template <typename T>
class Map {
public:
    explicit Map(T initial = {}) : cells_(static_cast<std::size_t>(region_size) * region_size, initial) {}
    static bool inside(int x, int z) { return x >= 0 && z >= 0 && x < region_size && z < region_size; }
    T& operator()(int x, int z) { return cells_[static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)]; }
    const T& operator()(int x, int z) const {
        return cells_[static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)];
    }

private:
    std::vector<T> cells_;
};

enum class Use : std::uint8_t { open, main_road, street, alley, plaza, quay, river, sea, wall, lot, apron, landmark };

constexpr bool is_road(Use use) {
    return use == Use::main_road || use == Use::street || use == Use::alley || use == Use::plaza || use == Use::quay;
}

enum class District : std::uint8_t { castle, cathedral, nobles, market, crafts, slums, docks };

struct Point {
    double x, z;
};

struct RoadSample {
    double x, z;
    double height;
    double along_x, along_z;  // unit vector in the road's direction
};

struct Road {
    std::vector<RoadSample> samples;  // about half a block apart
    int width = 5;
    Use use = Use::street;
};

struct Lot {
    int x0, z0, x1, z1;  // both ends included
    int y;               // height of the ground floor
    Dir front;           // the side facing the street
    District district;
    int width() const { return front == Dir::north || front == Dir::south ? x1 - x0 + 1 : z1 - z0 + 1; }
    int depth() const { return front == Dir::north || front == Dir::south ? z1 - z0 + 1 : x1 - x0 + 1; }
};

struct Rect {
    int x0, z0, x1, z1;
    bool contains(int x, int z) const { return x >= x0 && x <= x1 && z >= z0 && z <= z1; }
};


// A mill whose house is one of the lots, with its wheel in the river beside it.
struct Mill {
    int x, z;     // the last column of bank before the water, level with the middle of the wheel
    int y;        // the mill's floor
    int water;    // the river's surface there
    int deep;     // of the house, away from the river; 0 when the wheel hangs on an ordinary house
    int gap;      // from the bank back to the edge of the house's lot
    Dir river;    // the side the water is on
};

struct CityPlan {
    Map<float> height;     // of the finished ground; roads use the half steps
    Map<Use> use;
    Map<int> water;        // height of the water surface, or 0
    Map<float> deck;       // height of a bridge deck over this column, or 0
    Map<float> wall_distance{1e6f};
    std::vector<Road> roads;
    std::vector<Lot> lots;
    std::vector<Mill> mills;
    std::vector<Point> wall;  // the city wall's line, west to east round the north
    std::vector<int> gates;   // indices into roads whose crossing of the wall gets a gatehouse

    Rect cathedral{127, 172, 173, 262};
    int cathedral_y = 0;
    Rect castle{202, 36, 310, 142};
    int castle_y = 172;
    Point market{240, 322};

    int ground(int x, int z) const { return static_cast<int>(height(x, z)); }
};

inline constexpr int quay_y = 66;

CityPlan plan_city(const Land& land, std::uint64_t seed);
District district_at(const CityPlan& plan, int x, int z);
