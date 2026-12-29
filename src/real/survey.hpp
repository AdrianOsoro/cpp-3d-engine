// What the builders of the ground work out once about a region of the real map: every way with its height and its junctions,
// and for each block column the nearest road, path, track and area. Everything here depends only on things within the
// tile's margin, so two neighbouring regions work out the same about the columns near their border.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "real/tile.hpp"

namespace real {

// Values for each block column of the region and `pad` columns round it, in world coordinates.
template <typename T>
class Field {
public:
    Field() = default;
    Field(int x0, int z0, int pad, T fill) : x0_(x0 - pad), z0_(z0 - pad), side_(region_size + 2 * pad), cells_(static_cast<std::size_t>(side_) * static_cast<std::size_t>(side_), fill) {}
    bool empty() const { return cells_.empty(); }
    bool has(int x, int z) const { return x >= x0_ && z >= z0_ && x < x0_ + side_ && z < z0_ + side_; }
    T& at(int x, int z) { return cells_[index(x, z)]; }
    const T& at(int x, int z) const { return cells_[index(x, z)]; }
    // The nearest column that the field knows.
    const T& near(int x, int z) const { return cells_[index(std::clamp(x, x0_, x0_ + side_ - 1), std::clamp(z, z0_, z0_ + side_ - 1))]; }
    int x0() const { return x0_; }
    int z0() const { return z0_; }
    int side() const { return side_; }
    std::vector<T>& cells() { return cells_; }
    const std::vector<T>& cells() const { return cells_; }

private:
    std::size_t index(int x, int z) const { return static_cast<std::size_t>(z - z0_) * static_cast<std::size_t>(side_) + static_cast<std::size_t>(x - x0_); }
    int x0_ = 0, z0_ = 0, side_ = 0;
    std::vector<T> cells_;
};

inline constexpr int kPad = 24;  // of all fields but the land

enum class Hold : std::uint8_t { none, give_way, stop, lights };
// The end of a way at a junction: from the node to `to` or `from` there are no lines, and traffic waits at `stop`.
struct Mouth {
    std::int64_t node = 0;
    float from = 0, to = 0;     // unmarked, along the way
    float stop = -1;            // where vehicles wait; below 0: nowhere
    int outward = 1;            // +1 if the way leaves the junction in its own direction
    Hold hold = Hold::none;
    bool walk = false;          // people cross just inside the stop
};
struct Walk {                   // a crossing on its own, away from junctions
    float s = 0;
    bool lights = false;        // otherwise a zebra
};

struct Sample {
    Metres at;
    float s = 0;
    std::int64_t node = 0;      // 0: between the map's own points
    float base = 0, raise = 0;  // metres above the sea, and how far the way is lifted above that to pass over or under
    bool in_road = false;       // a tram track beside or between the lanes of a road lies level with them
};
// One way of the map with what was worked out about it.
struct Course {
    const Way* way = nullptr;
    std::vector<Sample> samples;  // a few blocks apart
    float half = 0, half_start = 0, half_end = 0;
    int storey = 0;               // 0: on the ground; above: bridges; below: tunnels
    bool flat_start = false, flat_end = false;  // goes on in another storey, so it ends square
    std::vector<Mouth> mouths;
    std::vector<Walk> walks;

    float length() const { return samples.back().s; }
    float half_at(float s) const;
    Sample at(float s) const;     // node is 0
    Metres ahead(float s) const;  // unit vector along the way
    const Mouth* mouth_at(float s) const;
};
enum class Sort : std::uint8_t { road, lane, path, tram, train };
Sort sort_of(const Way& way);
// 0: on the ground, above: bridges, below: tunnels. A way in a tunnel that the map puts on layer 0 leads through a building.
int storey_of(const Way& way);
bool is_motorway(const Way& way);
// Fast and no motorway: it has shoulders and guide posts where streets have kerbs and lamps.
bool is_country_road(const Way& way);

struct Near {
    float key = 1e6f;   // decides which way owns the column
    float out = 1e6f;   // beyond the edge of the nearest way of this sort; negative on it
    float side = 0;     // from the owner's middle line, positive on the right
    float s = 0;        // along the owner
    int course = -1;
};
struct Storey {
    std::map<Sort, Field<Near>> sorts;
    const Near* find(Sort sort, int x, int z) const;
};

struct Arm {
    int course = 0;
    float s = 0;
    int outward = 1;
    double angle = 0;           // atan2(z, x) away from the node
    float mouth = 0;            // from the node to where the other arms' roadways end
    bool through = false, inner = false;
};
struct Junction {
    std::int64_t node = 0;
    Metres at;
    std::vector<Arm> arms;
    int cluster = 0;            // junctions of divided roads belong together: the index of the first
    bool lights = false, roundabout = false;
};

struct Survey {
    const Tile* tile = nullptr;
    int x0 = 0, z0 = 0;
    Field<float> land;          // smoothed; reaches over the whole tile
    Field<std::int16_t> area;   // index into the tile's areas, -1: none
    Field<std::uint8_t> built;  // whether a building stands here
    Field<float> water;         // height of the water's surface; NaN: dry
    Field<float> to_water, from_shore;  // blocks to the nearest water, and on water to the nearest land
    std::vector<Metres> drops;  // waterfalls and rock faces whose land bush::sharpen_falls drew together
    std::vector<Course> courses;
    std::vector<Junction> junctions;
    std::map<int, Storey> storeys;
    Field<float> beyond_road;   // blocks to the nearest roadway, with the corners of junctions rounded off; 0 on it
    Field<std::uint8_t> island; // middle of a roundabout
};
// The ways alone, without what is worked out for each column of the ground.
Survey survey_ways(const Tile& tile);
Survey survey(const Tile& tile);

// Distance from each column to the nearest marked one.
Field<float> distance_to(const Field<std::uint8_t>& marked);
// Calls `cell` for each column of the region and its padding whose middle lies in the outline.
void fill_outline(const Outline& outline, int x0, int z0, int pad, const std::function<void(int, int)>& cell);
bool is_water(AreaKind kind);
// How far from a slanted line's middle its columns reach: with this, every step along the line has just one column, so the
// line is one clean staircase of single blocks.
inline float slant(Metres ahead) { return static_cast<float>(std::max(std::abs(ahead.x), std::abs(ahead.z))) / 2; }
inline int column(double v) { return static_cast<int>(std::floor(v)); }
inline double distance(Metres a, Metres b) { return std::hypot(a.x - b.x, a.z - b.z); }

}  // namespace real
