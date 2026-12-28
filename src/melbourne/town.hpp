// What every builder in Melbourne works with: the region in its own coordinates (x and z from the corner, h above the
// street), its usual materials, and small shapes. Nothing here depends on what was built before, unless it says so.
#pragma once

#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "melbourne/plan.hpp"
#include "metro/kit.hpp"

namespace melbourne {

enum class Plant : std::uint8_t { plane, elm, gum, fig, palm, small };

class Town {
public:
    Town(World& world, std::uint64_t seed, std::vector<metro::Spot>* spots);

    World& world() const { return *w_; }
    std::uint64_t seed() const { return seed_; }
    BlockId id(std::string_view state) const { return w_->id(state); }

    void set(int x, int h, int z, BlockId block) const { w_->set(kX0 + x, street_level + h, kZ0 + z, block); }
    void set(int x, int h, int z, const Mix& mix) const { set(x, h, z, mix.at(kX0 + x, street_level + h, kZ0 + z)); }
    void set(int x, int h, int z, std::string_view state) const { set(x, h, z, id(state)); }
    void set(int x, int h, int z, const char* state) const { set(x, h, z, id(state)); }
    void set(int x, int h, int z, const std::string& state) const { set(x, h, z, id(state)); }
    BlockId get(int x, int h, int z) const { return w_->get(kX0 + x, street_level + h, kZ0 + z); }
    bool empty(int x, int h, int z) const { return get(x, h, z) == air; }
    template <typename What>
    void fill(int x, int h, int z, const What& what) const {
        if (empty(x, h, z)) {
            set(x, h, z, what);
        }
    }
    // Includes both corners.
    template <typename What>
    void box(int x0, int h0, int z0, int x1, int h1, int z1, const What& what) const {
        const Mix mix = as_mix(what);
        for (int h = h0; h <= h1; ++h) {
            for (int z = z0; z <= z1; ++z) {
                for (int x = x0; x <= x1; ++x) {
                    set(x, h, z, mix);
                }
            }
        }
    }
    void clear(int x0, int h0, int z0, int x1, int h1, int z1) const { box(x0, h0, z0, x1, h1, z1, air); }

    // A plot for building on, seen from the street it faces.
    metro::Kit kit(const Block& b, Dir front, int h = 0) const {
        return metro::Kit(*w_, {kX0 + b.x0, kZ0 + b.z0, kX0 + b.x1, kZ0 + b.z1, front}, street_level + h, spots_);
    }

    void lamp(int x, int z) const;
    void plant(int x, int z, Plant kind, int h = 0) const;
    // A park: lawn with paths left alone, and trees scattered where `free` allows.
    void trees(const Block& b, Plant kind, int apart, const std::function<bool(int, int)>& free) const;
    void spot(std::string name, int x, int h, int z) const;

    Mix asphalt, bluestone, kerb, cobbles, lawn, steel, cream, brick, sandstone;

private:
    Mix as_mix(BlockId block) const { return Mix(block); }
    const Mix& as_mix(const Mix& mix) const { return mix; }
    Mix as_mix(std::string_view state) const { return Mix(id(state)); }

    World* w_;
    std::uint64_t seed_;
    std::vector<metro::Spot>* spots_;
};

std::string stair(std::string_view family, Dir up, bool top = false);
inline std::string slab(std::string_view family, bool top = false) { return std::string(family) + (top ? "_slab[type=top]" : "_slab[type=bottom]"); }
inline std::string along(std::string_view name, bool x) { return std::string(name) + (x ? "[axis=x]" : "[axis=z]"); }

// Block letters, three wide and five high, in the plot's own coordinates; also has the letters and marks that Kit lacks.
void write(const metro::Kit& kit, int u, int h, int v, std::string_view words, std::string_view block);
inline int written_width(std::string_view words) { return static_cast<int>(words.size()) * 4 - 1; }

// Each of these builds one part of the city. They touch only their own ground.
void lay_ground(const Town& t);
void lay_streets(const Town& t);
void furnish_streets(const Town& t);  // after the buildings
void build_station(const Town& t);        // Flinders Street Station
void build_square(const Town& t);         // Federation Square and St Paul's Cathedral
void build_river(const Town& t);          // bridges, quays and Southbank
void build_centre(const Town& t);         // the blocks of the central grid, with their laneways
void build_north(const Town& t);          // library, market, Exhibition Building, Carlton
void build_east(const Town& t);           // Parliament, gardens, sport and Richmond
void build_docklands(const Town& t);      // Southern Cross Station, the harbour and the wheel

}  // namespace melbourne
