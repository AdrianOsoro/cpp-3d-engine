// What the builders of wild nature share: one region under way, and what already stands in it.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <vector>

#include "city/plan.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"
#include "country/relief.hpp"
#include "country/roads.hpp"
#include "country/surface.hpp"
#include "country/waters.hpp"

namespace nature {

struct Wild {
    World& world;
    const Atlas& atlas;
    const Map<float>& height;  // of the finished ground, in coordinates within the region, as all maps here
    const Weather& weather;
    const RoadLayers& roads;
    const Waters& waters;
    Map<unsigned char>& used;  // builders mark what they take

    static bool inside(int x, int z, int margin = 0) { return x >= margin && z >= margin && x < region_size - margin && z < region_size - margin; }
    int top(int x, int z) const { return static_cast<int>(height(x, z)); }
    Climate climate(int x, int z) const {
        const double warm = weather.rough(x, z);
        return warm > kDryFrom ? Climate::dry : warm < kColdFrom ? Climate::cold : Climate::mild;
    }
    int wx(int x) const { return world.x0() + x; }
    int wz(int z) const { return world.z0() + z; }
    double road_distance(int x, int z) const {
        double nearest = 1e6;
        for (const RoadCell* cell : {&roads.freeway(x, z), &roads.rail(x, z), &roads.minor(x, z)}) {
            if (cell->point != nullptr) {
                nearest = std::min(nearest, static_cast<double>(cell->out));
            }
        }
        return nearest;
    }
    // Free of roads, water, buildings and other finds, all within this many blocks?
    bool is_free(int x, int z, int reach, double road_margin = 3, double water_margin = 2) const {
        if (!inside(x, z, reach)) {
            return false;
        }
        for (int oz = -reach; oz <= reach; ++oz) {
            for (int ox = -reach; ox <= reach; ++ox) {
                if (used(x + ox, z + oz) || road_distance(x + ox, z + oz) < road_margin || waters.out(x + ox, z + oz) < water_margin || top(x + ox, z + oz) <= sea_level) {
                    return false;
                }
            }
        }
        return true;
    }
    // Lowest and highest ground within this many blocks.
    std::pair<int, int> span(int x, int z, int reach) const {
        int low = top_y, high = 0;
        for (int oz = -reach; oz <= reach; ++oz) {
            for (int ox = -reach; ox <= reach; ++ox) {
                if (inside(x + ox, z + oz)) {
                    low = std::min(low, top(x + ox, z + oz));
                    high = std::max(high, top(x + ox, z + oz));
                }
            }
        }
        return {low, high};
    }
    void take(int x, int z, int reach) {
        for (int oz = -reach; oz <= reach; ++oz) {
            for (int ox = -reach; ox <= reach; ++ox) {
                if (inside(x + ox, z + oz)) {
                    used(x + ox, z + oz) = 1;
                }
            }
        }
    }
};

enum class Wood : std::uint8_t { none, open, meadow, oak, beech, birch, pine, dark_spruce, blossom, autumn, jungle, bamboo, heath, moor };

// Which kind of wood or open country lies here, by seed and place alone. None in dry places and by the sea.
// `warmth` is the roughened number, see rough_warmth.
Wood wood_at(const Atlas& atlas, double x, double z, double height, double warmth);

// Layered rock for cliffs, in world coordinates.
class Strata {
public:
    explicit Strata(World& world, std::uint64_t seed);
    BlockId at(int x, int y, int z) const;
    double softness(int x, int y, int z) const;  // from 0 to 1; soft layers weather back
private:
    double layer(int x, int y, int z) const;
    std::uint64_t seed_;
    std::array<Mix, 6> rocks_;
};

// Overhangs, scree, boulders, arches and volcanoes. After roads and buildings.
void shape_crags(Wild& wild, const Strata& strata);
// The least rock between a cave's roof and the open air, but for the first steps inside its mouth.
inline constexpr int kCaveCover = 5;
constexpr int kCaveMouth = 16;  // how far in that is

// A cave or an old mine: where to walk in, and places one can walk to from there. In world coordinates, at the feet.
struct Cavern {
    Vec3 mouth;
    std::vector<Vec3> rooms;
    bool is_mine;
};
// Digs them, each open on a hillside.
std::vector<Cavern> dig_caves(Wild& wild, const Strata& strata);
// Trees, forest floors and flowers. Returns which wood each column belongs to.
Map<Wood> plant_woods(Wild& wild);
// Something small to come across, at its foot in world coordinates.
struct Find {
    std::string_view kind;
    Vec3 at;
};
std::vector<Find> place_finds(Wild& wild);

// What a region holds that one would want to visit or to check.
struct Discoveries {
    std::vector<Cavern> caverns;
    std::vector<Find> finds;
};

}  // namespace nature
