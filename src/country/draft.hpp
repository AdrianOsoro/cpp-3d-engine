// A piece of land, or a vehicle, in its own coordinates: x runs along it and z across it, whichever way it lies in the
// world. Directions inside block states ("oak_stairs[facing=east]") are given in these coordinates too and are turned
// on the way out, so everything can be drawn once and then placed in any direction, or as its mirror image.
#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/world.hpp"

struct Bounds {
    int x0, z0, x1, z1;  // in the world, both corners included
    bool holds(int x, int z) const { return x >= x0 && x <= x1 && z >= z0 && z <= z1; }
};

class Draft {
public:
    // `along` and `across` are where local x and z point. Nothing is ever placed outside the bounds.
    Draft(World& world, int x, int y, int z, Dir along, Dir across, Bounds bounds);

    // A draft within this one, whose own x and z point in these local directions.
    Draft part(int x, int y, int z, Dir along = Dir::east, Dir across = Dir::south) const;

    int wx(int x, int z) const { return x_ + dx(along_) * x + dx(across_) * z; }
    int wy(int y) const { return y_ + y; }
    int wz(int x, int z) const { return z_ + dz(along_) * x + dz(across_) * z; }
    bool mirrored() const { return across_ != turn(along_, 1); }  // left and right change places
    Dir turned(Dir local) const;  // a local direction in the world
    World& world() const { return *world_; }

    BlockId id(std::string_view local_state) const;
    Mix mix(std::initializer_list<std::pair<std::string_view, double>> weighted) const { return world_->mix(weighted); }

    BlockId get(int x, int y, int z) const { return world_->get(wx(x, z), wy(y), wz(x, z)); }
    bool empty(int x, int y, int z) const { return get(x, y, z) == air; }
    void put(int x, int y, int z, BlockId block) const {
        if (bounds_.holds(wx(x, z), wz(x, z))) {
            world_->set(wx(x, z), wy(y), wz(x, z), block);
        }
    }
    void put(int x, int y, int z, std::string_view state) const { put(x, y, z, id(state)); }
    void put(int x, int y, int z, const Mix& blocks) const { put(x, y, z, blocks.at(wx(x, z), wy(y), wz(x, z))); }
    void put_if_air(int x, int y, int z, std::string_view state) const {
        if (empty(x, y, z)) {
            put(x, y, z, state);
        }
    }
    // Both corners included, in any order.
    void box(int x0, int y0, int z0, int x1, int y1, int z1, const Mix& blocks) const;
    void box(int x0, int y0, int z0, int x1, int y1, int z1, std::string_view state) const { box(x0, y0, z0, x1, y1, z1, Mix(id(state))); }
    void clear(int x0, int y0, int z0, int x1, int y1, int z1) const { box(x0, y0, z0, x1, y1, z1, Mix(air)); }
    // The four sides of a box, without floor or ceiling.
    void walls(int x0, int y0, int z0, int x1, int y1, int z1, const Mix& blocks) const;
    void walls(int x0, int y0, int z0, int x1, int y1, int z1, std::string_view state) const { walls(x0, y0, z0, x1, y1, z1, Mix(id(state))); }

    // A door, both halves; `facing` is where someone walking in is heading.
    void door(int x, int y, int z, std::string_view kind, Dir facing, bool right_hinge = false) const;
    // A flight of stairs going up towards `up`, `width` wide to its right, from the floor block at y. Clears headroom.
    void stairs_up(int x, int y, int z, Dir up, int steps, int width, std::string_view family, std::string_view below) const;
    // Figures 0 to 9 and capital letters, five blocks tall and three wide, lying on the ground with their tops towards
    // local north, or (standing) on a wall that is seen from the south.
    void write(int x, int y, int z, std::string_view text, std::string_view state, bool standing = false, int scale = 1) const;

private:
    World* world_;
    int x_, y_, z_;
    Dir along_, across_;
    Bounds bounds_;
    // Turning a state means taking its text apart; each is done once. Shared between plots that lie the same way.
    struct Known;
    std::shared_ptr<Known> known_;
};

inline constexpr int glyph_width = 4;  // with the gap after it
