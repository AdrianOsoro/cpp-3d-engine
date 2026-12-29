// What a builder knows about one building and what stands round it.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/extras.hpp"
#include "real/buildings.hpp"
#include "real/rooms.hpp"
#include "real/shape.hpp"

namespace real::built {

// For every column of a tile: whose building stands there, and how far the next street is.
class Field {
public:
    explicit Field(const Tile& tile);
    static constexpr float kFarAway = 1000;

    bool known(int x, int z) const { return x >= x0_ && z >= z0_ && x < x0_ + kTileSide && z < z0_ + kTileSide; }
    // The highest building over a column, and the next lower one there; -1 for none. Indices into tile.buildings.
    int owner(int x, int z) const { return known(x, z) ? owner_[at(x, z)] : -1; }
    int under(int x, int z) const { return known(x, z) ? under_[at(x, z)] : -1; }
    // Whether something stands on the ground there, however many raised parts lie over it.
    bool stands(int x, int z) const { return known(x, z) && stands_[at(x, z)] != 0; }
    // From the kerb of the nearest street, 0 or less on the carriageway. Lanes are streets too narrow for a footpath.
    float street(int x, int z) const { return known(x, z) ? street_[at(x, z)] : kFarAway; }
    bool lane(int x, int z) const { return known(x, z) && lane_[at(x, z)] != 0; }
    void put(int building, const Shape& shape, const std::vector<Building>& all);

private:
    std::size_t at(int x, int z) const { return static_cast<std::size_t>(z - z0_) * kTileSide + static_cast<std::size_t>(x - x0_); }
    int x0_, z0_;
    std::vector<int> owner_, under_;
    std::vector<std::uint8_t> stands_;
    std::vector<float> street_;
    std::vector<std::uint8_t> lane_;
};

class PlatformFloors;  // station_ways.hpp

// The lanes of the streets, kept as they were before the buildings came.
class Passages {
public:
    Passages(const World& world, const Tile& tile, const Field& field);
    // Takes away what stands on a lane; a building over it becomes a bridge.
    void clear(World& world, const Tile& tile, const Field& field, const PlatformFloors& platforms) const;

private:
    static constexpr int kNone = -100000;
    int floor_at(const World& world, int x, int z) const;
    std::vector<int> floor_;       // for each column of the region the block that carries the street
    std::vector<std::uint8_t> track_;  // 1 where a train runs
    std::vector<BlockId> before_;  // the blocks round it, column by column
};

enum class Style : std::uint8_t {
    glass_tower, concrete_tower, flats, office, victorian, warehouse_brick, terrace, weatherboard, brick_house, shed, big_box, church, school, civic, station, car_park
};

enum class Windows : std::uint8_t { none, curtain, bands, grid, sash, arched, wide, lancet, loft, triangles };
enum class Balconies : std::uint8_t { none, some, all };

// All materials are names of blocks; families have _stairs and _slab.
struct Look {
    Style style = Style::office;
    std::vector<std::pair<std::string, double>> wall{{"light_gray_concrete", 1}};
    std::string trim = "white_concrete", trim_family = "smooth_quartz", plinth = "stone_bricks";
    std::string glass = "light_blue_stained_glass", spandrel = "gray_concrete", mullion = "gray_concrete";
    std::string roof = "light_gray_concrete", roof_slab = "light_gray_concrete_slab", floor = "smooth_stone";
    std::string partition = "white_concrete", wood = "oak", step = "polished_andesite";
    Windows windows = Windows::bands;
    Balconies balconies = Balconies::none;
    int bay = 4, wide = 2;         // cells along the wall: from one window to the next, and of a window
    double storey = 3.8;
    int ground = 5;                // height of the ground storey
    int plant = 0;                 // of the rooms for machines on the roof
    bool shops = false, veranda = false, lace = false, parapet = true, cornice = false, fins = false, pilasters = false, pediment = false;
    bool bands = false;            // the edges of the floors show as lines of trim
    bool open_sides = false;       // a roof on posts wherever it does not stand at a street
    RoofKind roof_kind = RoofKind::flat;
    Use use_ground = Use::office, use_upper = Use::office;
};

struct Job {
    Job(World& w, const Tile& t, const Field& f, const Building& building) : world(w), tile(t), field(f), b(building) {}

    World& world;
    const Tile& tile;
    const Field& field;
    const Building& b;
    int index = 0;
    std::uint64_t seed = 0;
    Shape shape;
    Look look;
    int base = 0;                  // the block people stand on, inside
    int high = 0;                  // the top block is base + high
    int from = 0;                  // where it starts above the base if nothing carries it: a bridge between towers
    int lowest = 0;                // the same for any building, such as a tower on its podium
    int host = -1;                 // the building it stands on
    std::vector<int> floors;       // of the floor blocks, from the base; the last is the roof's
    int front = -1;                // the face with the main door, and that door's wall spot
    int door = -1;
    double shared_walls = 0;       // part of its walls that touch other buildings
    Axis axis;
    std::vector<Unit> units;
    std::map<int, Unit> mall;      // the shops of a shopping centre by their key
    std::vector<SignText>* signs = nullptr;

    int deck() const { return floors.back(); }
    bool mine(int x, int z) const { return x >= world.x0() && z >= world.z0() && x < world.x0() + region_size && z < world.z0() + region_size; }
    bool near_region(int x, int z, int around) const { return x >= world.x0() - around && z >= world.z0() - around && x < world.x0() + region_size + around && z < world.z0() + region_size + around; }
    bool touches_region(int around) const {
        return shape.x0 + shape.w + around > world.x0() && shape.x0 - around < world.x0() + region_size && shape.z0 + shape.d + around > world.z0() && shape.z0 - around < world.z0() + region_size;
    }
    // The height, from the base, from which this building shows at one of its columns: above a lower one it stands in.
    int starts_at(int x, int z) const;
    // Something that sticks out into a column outside; it gives way to other buildings, and to traffic.
    void jut(int x, int h, int z, BlockId block, bool low = false) const;
    BlockId id(std::string_view name) const { return world.id(name); }
};
constexpr int kClear = 4;  // blocks of a veranda above the footpath

std::string slab(const std::string& name, bool top = false);
// A name broken into the lines of a sign.
::SignText sign_of(std::string_view name, Dye ink = Dye::black);

// facades.cpp
bool can_enter(const Job& job, const WallSpot& spot);      // floor straight behind it, open ground before it
int street_beyond(const Job& job, const WallSpot& spot);  // steps to the next street, 0 if there is none in sight
void build_walls(Job& job);
void build_ground_front(Job& job);  // doors, shop fronts, verandas, steps
// grounds.cpp: what stands between the buildings
void build_grounds(World& world, const Tile& tile, const Field& field);
void build_st_kilda(World& world, const Tile& tile, const Field& field);  // Luna Park and the pier
bool on_pier(double x, double z);  // where houses stand on the deck, not on the ground
inline constexpr int kPierDeck = kSea + 2;
bool is_christian(const Tile& tile, const Building& building);
void crown_church(Job& job);
std::string brand_colour(const Tile& tile, double x, double z);  // of the petrol station there, white if there is none
// malls.cpp: shopping centres
bool is_mall(const Building& building, int area);
void crown_mall(Job& job);
// Remembers the water on open ground and gives it back where a building took it. water_guard.cpp
class WaterGuard {
public:
    WaterGuard(const World& world, const Tile& tile, const Field& field, BlockId water);
    void restore(World& world) const;

private:
    BlockId water_;
    std::vector<Vec3> wet_;
};
// courtyards.cpp
void open_courtyards(World& world, const Tile& tile, const Field& field);
// shop_signs.cpp
bool wants_a_sign(const Spot& spot);
std::vector<std::optional<Vec3>> signs_of_shops(const World& world, const Tile& tile);  // for each spot its own sign, near it
void name_shops(World& world, const Tile& tile, const Field& field);
// roofs.cpp
int eaves_of(const Job& job);       // the height of the walls under a pitched roof
void build_roof(Job& job);
// looks.cpp
Look look_of(const Tile& tile, const Building& building, const Shape& shape, double shared_walls, const std::vector<Unit>& units, std::uint64_t seed);

// landmarks/: gives a famous building its own look before it is built, and what no other has once it stands.
void dress_landmark(Job& job);
Mix mix_of(World& world, const std::vector<std::pair<std::string, double>>& parts);
// `sure` says where both regions of a border know what stands.
void build_yard(Job& job, const std::function<bool(int, int)>& sure);
bool build_landmark(Job& job);  // true if nothing more is to be built of this part
void crown_landmark(Job& job);
// The things from the map's spots: statues, fountains, memorials.
void build_monuments(World& world, const Tile& tile, const Field& field, std::vector<SignText>* signs);

}  // namespace real::built
