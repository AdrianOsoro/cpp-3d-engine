// What carries power and signals across the land: high-voltage lines from power stations to cities and between cities,
// wooden poles beside country roads, masts on hills and water towers by villages. Lines are worked out from the seed and
// the place alone, so two regions built at different times agree about the wires that cross their border.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"
#include "country/drives.hpp"
#include "country/sites.hpp"

namespace industry {

enum class PostKind : std::uint8_t {
    pylon,       // a steel tower in a straight stretch
    corner,      // the line turns a right angle here
    outlet,      // the first post, within a power station
    substation,  // the last post, in a fenced yard of its own
    pole,        // a wooden one by a road
};

struct Post {
    PostKind kind;
    int x, z;
    int foot;        // height of the ground there
    int height;      // to the top
    int arm_x, arm_z;  // where the wire one block to the right of the line passes, from the post's middle
};

struct Line {
    std::vector<Post> posts;
    int x0, z0, x1, z1;  // everything it touches lies within these
};

class Lines {
public:
    explicit Lines(const Atlas& atlas) : atlas_(atlas) {}

    // Every line that touches this region: high-voltage first, then poles.
    std::vector<std::shared_ptr<const Line>> in(int region_x, int region_z) const;

private:
    using LinePtr = std::shared_ptr<const Line>;
    // What a post must keep clear of, on a net of small squares.
    struct Region {
        std::vector<Site> sites;
        std::vector<Footprint> built;  // rest areas, stations, resorts and the like
        std::optional<Village> village;
        std::vector<std::shared_ptr<const Highway>> roads;
        std::vector<unsigned char> near_road;
    };
    struct Spot {
        int x, z;
    };
    const Region& region(int region_x, int region_z) const;
    const Region& region_at(double x, double z) const;
    bool by_road(int x, int z) const;
    // How bad it would be to put a post here; 0 is fine.
    double trouble_at(int x, int z) const;
    double trouble_over(int x, int z, const Site* own) const;
    struct Reach {
        int x0, z0, x1, z1;  // a line may not leave this
    };
    std::optional<double> cost_of(const std::vector<Spot>& corners, const Site* own, const Reach& reach) const;
    // A line's corners, the cheapest found from one place to any of several others.
    struct Route {
        std::vector<Spot> corners;
        double cost;
    };
    std::optional<Route> route(Spot from, std::optional<Dir> way, const Site* own, const std::vector<Spot>& ends, const Reach& reach) const;
    LinePtr raise(const std::vector<Spot>& corners, const Site* own) const;
    std::vector<LinePtr> from_station(int region_x, int region_z) const;
    LinePtr between(const CitySite& from, bool east) const;
    std::vector<LinePtr> beside(const std::shared_ptr<const Highway>& road) const;

    const Atlas& atlas_;
    // Remembered answers; they never change what is returned.
    mutable std::map<std::pair<int, int>, Region> regions_;
    mutable std::map<std::pair<int, int>, std::vector<LinePtr>> stations_;
    mutable std::map<std::pair<std::pair<int, int>, bool>, LinePtr> trunks_;
    mutable std::map<const Highway*, std::vector<LinePtr>> poles_;
};

// The half size of the ground a post stands on, which must stay free of everything else.
int footing_of(const Post& post);
// Whether trees here would touch the wires.
bool under_wires(const Line& line, int x, int z);
void build_line(World& world, const Line& line);

// Single tall things within one region. `is_free` says whether a square of ground can be taken, given its middle and
// half size, in the world; `take` marks it as taken.
struct FreeLand {
    std::function<bool(int x, int z, int half, int slope)> is_free;
    std::function<void(int x, int z, int half)> take;
    std::function<int(int x, int z)> top;  // of the ground
};
void build_masts(World& world, const Atlas& atlas, const FreeLand& land);
void build_water_tower(World& world, const Atlas& atlas, const FreeLand& land);

// Where a river drops from one level to the next, a dam can hold it. (x, z) is the middle of the river at the drop.
struct DamPlace {
    int x, z;
    Dir downstream;
    int half_width;    // of the river
    int above, below;  // the highest blocks of water on either side
};
// A curved wall from bank to bank with a road on top, spillways, and a powerhouse with turbines at its foot. It takes
// up half_width + 14 blocks to either side, 16 upstream and 34 downstream. The river must already be in place.
void build_dam(World& world, const DamPlace& place);

}  // namespace industry
