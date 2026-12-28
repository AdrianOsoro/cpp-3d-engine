// Tools for building on one plot in its own coordinates: u left to right as seen from its street, v away from the
// street, h above the pavement (h = 0 is the ground's top block).
#pragma once

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "building/frame.hpp"
#include "core/world.hpp"
#include "detail/nature.hpp"
#include "metro/layout.hpp"

namespace metro {

// A place that people should be able to walk to; the tests try to reach every one of them.
struct Spot {
    std::string name;
    int x, y, z;
};

class Kit {
public:
    Kit(World& world, const Plot& plot, int ground, std::vector<Spot>* spots, bool mirrored = false)
        : w_(&world), plot_(plot), y_(ground), spots_(spots), mirrored_(mirrored) {}
    Kit part(int u0, int v0, int u1, int v1, int turned = 0) const;  // a smaller plot inside this one

    Kit raised(int h) const;  // the same plot with h = 0 on a higher floor
    Kit only_on(BlockId floor) const;  // furnishes only where the floor is this block, which keeps it inside odd shapes

    int width() const { return plot_.width(); }
    int depth() const { return plot_.depth(); }
    int ground() const { return y_; }
    World& world() const { return *w_; }
    int x(int u, int v) const { return plot_.x(mirrored_ ? width() - 1 - u : u, v); }
    int z(int u, int v) const { return plot_.z(mirrored_ ? width() - 1 - u : u, v); }
    Dir dir(Side side) const;

    BlockId id(std::string_view state) const { return w_->id(state); }
    BlockId get(int u, int h, int v) const { return w_->get(x(u, v), y_ + h, z(u, v)); }
    bool empty(int u, int h, int v) const { return get(u, h, v) == air; }
    void put(int u, int h, int v, BlockId block) const { w_->set(x(u, v), y_ + h, z(u, v), block); }
    void put(int u, int h, int v, const Mix& mix) const { put(u, h, v, mix.at(x(u, v), y_ + h, z(u, v))); }
    void put(int u, int h, int v, std::string_view state) const { put(u, h, v, id(state)); }
    void put(int u, int h, int v, const char* state) const { put(u, h, v, id(state)); }
    void put(int u, int h, int v, const std::string& state) const { put(u, h, v, id(state)); }
    // For furniture: only into empty space that has a floor.
    bool furnish(int u, int h, int v, std::string_view state) const;

    // Includes both corners.
    template <typename What>
    void box(int u0, int h0, int v0, int u1, int h1, int v1, const What& what) const {
        const Mix mix = as_mix(what);
        for (int h = h0; h <= h1; ++h) {
            for (int v = v0; v <= v1; ++v) {
                for (int u = u0; u <= u1; ++u) {
                    put(u, h, v, mix);
                }
            }
        }
    }
    // Only the four sides of the box.
    template <typename What>
    void ring(int u0, int h0, int v0, int u1, int h1, int v1, const What& what) const {
        box(u0, h0, v0, u1, h1, v0, what);
        box(u0, h0, v1, u1, h1, v1, what);
        box(u0, h0, v0, u0, h1, v1, what);
        box(u1, h0, v0, u1, h1, v1, what);
    }
    void clear(int u0, int h0, int v0, int u1, int h1, int v1) const { box(u0, h0, v0, u1, h1, v1, air); }

    // States with a facing given by side.
    std::string facing(std::string_view name, Side side, std::string_view rest = "") const;
    std::string stairs(std::string_view family, Side up, bool top = false) const { return facing(std::string(family) + "_stairs", up, top ? "half=top" : "half=bottom"); }
    std::string axis(std::string_view name, Side along) const;

    // `in` points from outside to inside.
    void door(int u, int h, int v, Side in, std::string_view wood, bool right_hinge = false) const;
    void bed(int u, int h, int v, Side head, std::string_view colour) const;
    // Steps climb one block each from (u, v) towards `up`, `wide` blocks to the right or the back, with headroom cut.
    void flight(int u, int h, int v, Side up, int steps, int wide, std::string_view family, bool solid) const;
    // An enclosed staircase that serves every level: `rises` are the heights from each level to the next. It takes
    // `stairwell_length(rises)` along u and 5 along v, and its doors open towards the front. With `to_roof` the last
    // level is a roof, and the stair gets a hut with a door there. Run it after the floors are in place.
    void stairwell(int u, int h, int v, std::span<const int> rises, const Mix& wall, std::string_view step, bool to_roof) const;
    static int stairwell_length(std::span<const int> rises);

    void tree(int u, int v, Tree kind, std::uint64_t seed, int h = 0) const;
    void palm(int u, int v, std::uint64_t seed, int h = 0) const;
    void lamp(int u, int v, int height = 6) const;
    void bench(int u, int h, int v, Side back, std::string_view family = "spruce") const;
    // Capital letters and digits, 3 wide and 5 high with one between, read from the front. (u, h) is the lower left.
    void text(int u, int h, int v, std::string_view words, std::string_view block) const;
    static int text_width(std::string_view words);

    // Tells the automatic checks that a building with rooms stands here.
    void note_building(int u0, int v0, int u1, int v1, std::string_view what) const;
    void spot(std::string name, int u, int h, int v) const;  // h is the floor to stand on

private:
    static Mix as_mix(BlockId block) { return Mix(block); }
    static const Mix& as_mix(const Mix& mix) { return mix; }
    Mix as_mix(std::string_view state) const { return Mix(id(state)); }

    World* w_;
    Plot plot_;
    int y_;
    std::vector<Spot>* spots_;
    bool mirrored_;
    BlockId only_on_ = air;
};

// What a public building is made of.
struct Shell {
    Mix wall;
    std::string base;    // the lowest course
    std::string pier;    // stands one block proud of the wall
    std::string band;    // edge of every floor
    std::string glass;
    std::string trim;    // stairs family, for sills and cornices
    std::string floor;
    std::string inner;   // partitions
    std::string wood;    // doors
    int bay = 5;         // from one pier to the next
    int sill = 1;        // solid courses under each window
};

// One storey: floor, walls with proud piers, recessed windows, sills and a ledge. Its ceiling is the next storey's floor.
void storey(const Kit& kit, int u0, int v0, int u1, int v1, int h, int height, const Shell& shell);
// The slab on top with a cornice and parapet, and ceiling lights under it.
void flat_roof(const Kit& kit, int u0, int v0, int u1, int v1, int h, const Shell& shell, std::string_view surface = "smooth_stone");
void ceiling_lights(const Kit& kit, int u0, int v0, int u1, int v1, int h, int every = 5);
// A 3-wide way in through the front wall, with double doors, lights and a canopy.
void grand_entrance(const Kit& kit, int u, int v, int h, const Shell& shell, int canopy = 3);

struct Room {
    int u0, v0, u1, v1;  // inside its walls
    int h;               // floor
    int height;          // to the next floor
    int floor, index;    // index counts along the corridor
    bool at_front;
    int door_u;          // where its door is, in the wall towards the corridor
};

// A building with a corridor down the middle of every floor, rooms on both sides, a hall behind the front door and one
// staircase to every floor and the roof.
struct Wing {
    int u0, v0, u1, v1;
    std::vector<int> rises;  // height of every floor
    int room = 7;            // width of a room, roughly
    int front_rows = 7;      // depth of the front rooms, inside
};
// Returns the height of the roof slab.
int corridor_building(const Kit& kit, const Wing& wing, const Shell& shell, std::string_view name, const std::function<void(const Room&)>& fit);

// Grows a tree as grow_tree does, but not through walls into the rooms behind them.
void plant_tree(World& world, int x, int y, int z, Tree kind, Rng rng);
void grow_palm(World& world, int x, int y, int z, std::uint64_t seed);
// Rows of solar panels, air units and vents on whatever is free of a flat roof, with room to walk between them.
void roof_plant(const Kit& kit, int u0, int v0, int u1, int v1, int h, std::uint64_t seed);
void air_conditioning(const Kit& kit, int u, int h, int v);

}  // namespace metro
