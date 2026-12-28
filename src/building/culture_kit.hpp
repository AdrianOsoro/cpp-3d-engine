// The shared part of all building cultures. A culture describes a building as a few boxes with roofs and says what they
// are made of; this turns them into a closed, lit, furnished house in which every room can be reached. Coordinates are
// those of Frame: u to the right along the street, v away from it, h up from the ground's surface block.
#pragma once

#include <string>
#include <vector>

#include "building/culture.hpp"
#include "building/frame.hpp"

namespace culture {

enum class RoofForm : std::uint8_t { gable, steep, shallow, hip, curved, gambrel, vault, dome, shed, flat };
enum class Corner : std::uint8_t { plain, post, crossed_logs, quoins };
enum class Pane : std::uint8_t { small, pair, tall, wide, arch, lattice, screen, glazed };

struct Mass {
    int u0, v0, u1, v1;  // outer faces of the walls, both included
    int floors = 1;
    RoofForm roof = RoofForm::gable;
    bool ridge_u = true;  // the ridge runs along the street
    int paint = -1;       // which of Look::paints its walls have; -1 for the usual ones
    int eaves = 1;
    bool contains(int u, int v) const { return u >= u0 && u <= u1 && v >= v0 && v <= v1; }
};

struct RoofSet {
    Mix full;
    std::string stairs, slab;
};

struct Look {
    int storey = 4;             // from one floor to the next
    Mix base, low, high;        // foundation, ground floor walls, upper walls
    std::string base_stairs, base_slab;
    std::string log;            // if set, walls are laid of this log
    std::vector<Mix> paints;
    std::string post = "oak_log";    // corners and door frames; axis is added for logs
    std::string beam;                // band at each floor; empty for none
    Corner corner = Corner::post;
    bool framed = false;             // posts between all windows
    std::string wood = "oak";        // stairs, fences, furniture
    std::string door = "oak";
    std::string shutter;             // wood of the shutters; empty for none
    std::string floor = "oak_planks";
    RoofSet roof, trim;              // trim is for ridges and verges
    Pane pane = Pane::pair;
    std::string glass = "glass_pane";
    std::string sill;                // slab under windows; empty for none
    double flowers = 0.3;
    std::string chimney, chimney_top;  // a full block and what crowns it; empty for none
    Mix ground, path;
    std::string cloth = "red";       // beds, carpets and awnings
    bool low_seats = false;          // cushions round low tables instead of chairs
};

class Builder {
public:
    Builder(World& world, const Lot& lot, Look style, std::uint64_t seed);

    // --- Set these before raise() ---
    Look look;
    std::vector<Mass> masses;
    int raised = 0;           // height of the ground floor above the land
    bool open_below = false;  // on posts instead of a solid plinth
    int porch = 0;            // depth of the deck before the door
    int porch_u0 = 0, porch_u1 = 0;
    bool porch_roof = false;
    int door_u = -1;          // chosen if left alone
    bool divide = true;       // a wall across each larger floor

    void raise();                    // foundation, floors, walls, roofs, windows, door, stairs
    void furnish(Role role);         // after the culture's own features inside
    Built finish();                  // steps down to the street

    // --- For the features of each culture ---
    World& world() const { return f_.world(); }
    Rng& rng() { return rng_; }
    int width() const { return width_; }
    int depth() const { return depth_; }
    int floor_at(int storey) const { return raised + storey * look.storey; }  // the row of that floor's planks
    int door_v() const { return door_v_; }
    int tallest() const { return tallest_; }
    BlockId get(int u, int h, int v) const { return f_.get(u, h, v); }
    bool is_air(int u, int h, int v) const { return get(u, h, v) == air; }
    // Nothing is ever put outside the lot.
    bool on_lot(int u, int v) const { return u >= 0 && v >= 0 && u < width_ && v < depth_; }
    template <typename Block>
    void put(int u, int h, int v, const Block& block) const {
        if (on_lot(u, v)) {
            f_.put(u, h, v, block);
        }
    }
    void put_if_air(int u, int h, int v, std::string_view state) const {
        if (on_lot(u, v)) {
            f_.put_if_air(u, h, v, state);
        }
    }
    template <typename Block>
    void box(int u0, int h0, int v0, int u1, int h1, int v1, const Block& block) const {
        for (int h = h0; h <= h1; ++h) {
            for (int v = v0; v <= v1; ++v) {
                for (int u = u0; u <= u1; ++u) {
                    put(u, h, v, block);
                }
            }
        }
    }
    std::string facing(std::string_view name, Side side, std::string_view rest = "") const { return f_.facing(name, side, rest); }
    std::string pole(const std::string& name) const;               // upright, whether or not it has an axis
    std::string lying(const std::string& name, Side along) const;  // on its side
    std::string trapdoor(const std::string& wood, Side side, bool open, bool top) const;
    bool in_plan(int u, int v, int storey) const;
    bool is_wall(int u, int v, int storey) const;
    bool is_inside(int u, int v, int storey) const { return in_plan(u, v, storey) && !is_wall(u, v, storey); }
    bool keeps_clear(int u, int v) const;  // the way from street to door
    bool is_yard(int u, int v) const { return on_lot(u, v) && !in_plan(u, v, 0) && !on_deck(u, v) && !keeps_clear(u, v); }
    bool on_deck(int u, int v) const { return porch > 0 && v < door_v_ && v >= door_v_ - porch && u >= porch_u0 && u <= porch_u1; }
    int highest(int u, int v) const;       // the highest block in this column, above the land
    void fence(const std::string& block, int v_to);    // round the yard from the street back to v_to, open at the door
    void plant(int u, int v, std::string_view state);  // on the yard's ground, if nothing is there
    void tree(int u, int v, std::string_view log, std::string_view leaves, int height, double radius);
    void palm(int u, int v, int height);
    void lamp(int u, int v, const std::string& post, int height);
    void woodpile(int u0, int v, int length, int height, const std::string& log);
    void awning(int u0, int u1, int h, int v, const std::string& colour);  // stripes, two deep, in front of row v
    void conifer(int u, int v, int height);
    // A door through the wall at u, v of an upper floor on to a balcony or a flat roof in front of it.
    void upper_door(int storey, int u, int v);
    void balcony(int storey, int u0, int u1, int v, const std::string& rail);  // before the wall at v, with its door
    // A ladder up an outside wall to the flat roof of a part; false if there is no room for one.
    bool roof_ladder(const Mass& part);
    bool on_roof(int u, int v, int floors) const {  // free, walkable flat roof
        return on_lot(u, v) && in_plan(u, v, floors - 1) && !is_wall(u, v, floors - 1) && !in_plan(u, v, floors) && is_air(u, floor_at(floors) + 1, v);
    }
    void pergola(int u0, int v0, int u1, int v1, int h, const std::string& leaves);  // four posts and a leafy roof on row h
    void finial(const Mass& part, const std::string& block, int height);  // on both ends of a ridge
    // Shows goods outside: a counter before the wall at v, from u0 to u1.
    void stall(int u0, int u1, int v);

private:
    struct Run {
        int u, v, along_u, along_v, length;
        Side out;
    };
    using Cells = std::vector<std::pair<int, int>>;

    void prepare();
    void build_floors();
    void build_roofs();
    void gable_windows();
    int roof_height(const Mass& m, int u, int v) const;
    std::vector<Run> runs(int storey) const;
    void facades(int storey);
    void window(const Run& run, int storey, int from, int to);
    void choose_door();
    void build_door();
    void build_deck();
    void place_stairs();
    void build_stairs();
    void build_partitions();
    void build_hearth();
    void hang_lights(int storey, const Cells& room);
    std::vector<Cells> rooms_of(int storey) const;
    bool still_joined(int storey) const;
    Mix wall_mix(int u, int v, int storey) const;
    bool on_stairs(int u, int v, int margin) const;
    unsigned char& taken(int storey, int u, int v) { return taken_[static_cast<std::size_t>(storey)][static_cast<std::size_t>(v * width_ + u)]; }
    unsigned char taken(int storey, int u, int v) const { return taken_[static_cast<std::size_t>(storey)][static_cast<std::size_t>(v * width_ + u)]; }

    Frame f_;
    Rng rng_;
    int width_, depth_, lot_y_;
    int door_v_ = 0;
    int tallest_ = 1;
    int hearth_u_ = -1, hearth_v_ = -1;
    Side hearth_out_ = Side::back;
    bool ladder_ = false;
    bool stair_along_u_ = true;
    int stair_u_ = -1, stair_v_ = -1;  // first step
    // Per storey and cell: 0 free, 1 furniture or stairs, 2 dividing wall, 3 doorway in one, 4 kept free.
    std::vector<std::vector<unsigned char>> taken_;
    Built built_;
};

// One function for each culture, in culture_north.cpp, culture_south.cpp and culture_east.cpp.
Built build_log(World& world, const Lot& lot, Role role, std::uint64_t seed);
Built build_coast(World& world, const Lot& lot, Role role, std::uint64_t seed);
Built build_desert(World& world, const Lot& lot, Role role, std::uint64_t seed);
Built build_canal(World& world, const Lot& lot, Role role, std::uint64_t seed);
Built build_slate(World& world, const Lot& lot, Role role, std::uint64_t seed);
Built build_stilt(World& world, const Lot& lot, Role role, std::uint64_t seed);
Built build_garden(World& world, const Lot& lot, Role role, std::uint64_t seed);
Built build_hillside(World& world, const Lot& lot, Role role, std::uint64_t seed);
Built build_prairie(World& world, const Lot& lot, Role role, std::uint64_t seed);
Built build_eco(World& world, const Lot& lot, Role role, std::uint64_t seed);

}  // namespace culture
