// Farming in the countryside: farmsteads and their yards, fields, orchards, vineyards, and the places that live off them.
// Planned on the land that roads, villages and big sites leave free; built after the ground is in place.
#pragma once

#include <cstdint>
#include <functional>
#include <string_view>
#include <utility>
#include <vector>

#include "city/plan.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"
#include "country/roads.hpp"

enum class FarmKind : std::uint8_t {
    smallholding, mixed, dairy, grain, hill, finca, northern,                    // where farmers live
    winery, mill, glasshouse, nursery, fishery, farm_shop, market,  // what stands by itself
};
std::string_view name_of(FarmKind kind);
constexpr bool is_farmstead(FarmKind kind) { return kind <= FarmKind::northern; }

enum class Crop : std::uint8_t {
    pasture, mown, ploughed, stubble,
    wheat, green_corn, maize, potatoes, carrots, beets, pumpkins, melons,
    sunflowers, rape, lavender, flax, tulips,
    rice, cranberries,
    orchard, olives, dates, vines, berries, hops,
};
std::string_view name_of(Crop crop);

enum class Beast : std::uint8_t { cow, sheep, pig, chicken, horse, goat, donkey, dog, cat, bee, fish };

enum class FarmWork : std::uint8_t {
    milking, feeding, mucking_out, grooming, egg_collecting, gardening, cooking, repairing, forking_hay, bagging_grain,
    ploughing, sowing, weeding, watering, harvesting, picking, pruning, herding, turning_hay,
    pressing, tasting, milling, potting, beekeeping, fishing, selling, buying,
};

// ---- Where animals and workers belong. World coordinates; `feet` is the free block that the feet are in. ----

struct Pasture {
    Beast kind;
    int head;                  // how many suit its size
    std::vector<Vec3> ground;  // every free place to stand; closed all round, so nothing here reaches a crop
};
struct Stall {
    Beast kind;
    Vec3 feet;
    Dir facing;  // towards its food
};
struct WorkPlace {
    FarmWork work;
    Vec3 feet;
    Dir facing;  // towards what is worked on
};
struct Parking {
    enum class Of : std::uint8_t { tractor, trailer, car, van } of;
    Vec3 feet;  // the middle
    Dir facing;
};
struct FarmBuilding {
    std::string_view name;
    Vec3 inside;  // a place to stand within
};
struct FarmField {
    Crop crop;
    int x0, z0, x1, z1;
    std::vector<WorkPlace> work;  // what the season asks for here
};
struct Farmstead {
    FarmKind kind;
    int x0, z0, x1, z1;
    int ground;
    Dir front;
    Vec3 gate, road;  // the ends of its track
};

struct Farms {
    std::vector<Farmstead> steads;
    std::vector<FarmBuilding> buildings;
    std::vector<FarmField> fields;
    std::vector<Pasture> pastures;
    std::vector<Stall> stalls;
    std::vector<WorkPlace> work;  // in and round the buildings, all year
    std::vector<Parking> parking;
};

// The farms of one countryside region, without the region itself; empty where there is a city. Takes some tenths of a
// second and about 130 MB while it runs, so keep the answer.
Farms farms_in(const Atlas& atlas, int region_x, int region_z);

// ---- For the builder of the countryside. ----

struct FarmPlot {
    FarmKind kind;
    Rect box;  // within the region, like everything in the plan
    int y;
    Dir front;
    Climate climate;
    std::uint64_t seed;
    std::vector<std::pair<int, int>> track;  // the middle of the lane from the gate to the road
};

enum class Part : std::uint8_t { none, inside, edge, lane, gate_x, gate_z };  // a gate's name is the way one walks through

struct FieldPlan {
    Crop crop = Crop::pasture;
    FarmKind owner = FarmKind::mixed;
    Climate climate = Climate::mild;
    bool turned = false;     // rows run east to west
    double slant = 0;        // sideways blocks for each block along a row
    int terrace = 1;         // height of each step
    Rect box{region_size, region_size, -1, -1};
    int size = 0;
    std::uint64_t seed = 0;
};

struct FarmPlan {
    std::vector<FarmPlot> plots;
    std::vector<FieldPlan> fields;
    Map<std::int16_t> field{-1};
    Map<Part> part{Part::none};
    Map<unsigned char> track;
};

struct FarmLand {
    const Atlas& atlas;
    int x0, z0;  // the region's corner in the world
    Map<float>& height;
    Map<unsigned char>& used;
    const RoadLayers& roads;
    // Whether a column is free of roads, water and anything else by this many blocks.
    std::function<bool(int x, int z, float margin)> clear;
};

// Chooses places and shapes the land for them; marks them as used.
FarmPlan plan_farms(const FarmLand& land);
// Builds and plants everything, after the ground and the roads. Says where animals and people belong.
Farms build_farms(World& world, const FarmLand& land, const FarmPlan& plan);
