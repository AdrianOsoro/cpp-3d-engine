// What the buildings of a farm share: materials, a timber shell with a roof, doors, windows, and the notes on who
// belongs where. A piece has its own coordinates: u to the right, v inwards, the yard in front; walls stand one block
// inside its edge, so eaves and brackets stay on its own ground.
#pragma once

#include <string>
#include <string_view>

#include "building/frame.hpp"
#include "country/farms.hpp"

struct Stuff {
    Mix base, wall, roof, floor;
    std::string base_stairs, roof_stairs, roof_slab, trim_stairs, trim_slab;
    std::string post;  // a log, without its axis
    std::string wood;  // prefix of doors, fences, planks and trapdoors
    std::string rail;  // between animals
};

enum class Shape : std::uint8_t { gable, gambrel, low };

struct Piecework {
    World& w;
    Farms& farms;
    Frame f;
    int width, depth;
    Climate climate;
    FarmKind kind;
    const Stuff& stuff;
    Rng rng;

    Vec3 at(int u, int y, int v) const { return {f.x(u, v), f.y() + y, f.z(u, v)}; }
    void building(std::string_view name, int u, int y, int v) { farms.buildings.push_back({name, at(u, y, v)}); }
    void work(FarmWork what, int u, int y, int v, Side facing) { farms.work.push_back({what, at(u, y, v), f.dir(facing)}); }
    void stall(Beast beast, int u, int y, int v, Side facing) { farms.stalls.push_back({beast, at(u, y, v), f.dir(facing)}); }
    void park(Parking::Of what, int u, int v, Side facing) { farms.parking.push_back({what, at(u, 1, v), f.dir(facing)}); }

    std::string log(std::string_view along) const { return stuff.post + "[axis=" + std::string(along) + "]"; }
    std::string beam(Side along) const { return f.axis(stuff.post, along); }
    std::string planks() const { return stuff.wood + "_planks"; }
};

struct Walls {
    int u0, v0, u1, v1;  // outer faces
    int height;
    Shape shape;
    bool ridge_along_u;
    int ridge() const;  // height of the highest roof block
};

// Floor, walls with posts and brackets, tie beams with lanterns, and a roof. Everything inside is cleared.
void raise_shell(Piecework& p, const Walls& walls);
// A way through a wall, with the ground before it kept free. `from` and `to` run along the wall.
void cut_opening(Piecework& p, const Walls& walls, Side side, int from, int to, int height);
void hang_door(Piecework& p, const Walls& walls, Side side, int at);
// Two leaves of a barn door, folded back against the wall beside an opening.
void fold_doors(Piecework& p, const Walls& walls, Side side, int from, int to, int height);
// Windows between the posts, wherever the wall is still whole.
void add_windows(Piecework& p, const Walls& walls, Side side, int sill, int head);
// Fence round a rectangle; gaps are left where something already stands.
void fence_round(Piecework& p, int u0, int v0, int u1, int v1, std::string_view fence);

// The pieces that people trade, make or grow things in; the rest are in farm_buildings.cpp.
void build_winery(Piecework& p);
void build_press_barn(Piecework& p);
void build_windmill(Piecework& p);
void build_glasshouse(Piecework& p);
void build_potting_shed(Piecework& p);
void build_nursery_beds(Piecework& p);
void build_fish_pond(Piecework& p);
void build_smokehouse(Piecework& p);
void build_shop(Piecework& p);
void build_market_hall(Piecework& p);
void build_beehives(Piecework& p);
