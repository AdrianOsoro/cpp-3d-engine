// A building's own coordinates: u runs left to right as seen from the street, v runs from the front wall inwards.
// The same code then builds houses facing any direction.
#pragma once

#include <format>
#include <string>
#include <string_view>

#include "core/world.hpp"

enum class Side : int { back = 0, right = 1, front = 2, left = 3 };
inline constexpr Side all_sides[]{Side::back, Side::right, Side::front, Side::left};
constexpr Side across(Side s) { return static_cast<Side>((static_cast<int>(s) + 2) & 3); }
constexpr int du(Side s) { return s == Side::right ? 1 : s == Side::left ? -1 : 0; }
constexpr int dv(Side s) { return s == Side::back ? 1 : s == Side::front ? -1 : 0; }

class Frame {
public:
    // The origin is the front left corner, seen from the street that `front` faces.
    Frame(World& world, int x, int y, int z, Dir front) : world_(&world), x_(x), y_(y), z_(z), front_(front) {}

    // Seen from a street to the south, back is north and right is east, which is how both enums are numbered.
    Dir dir(Side s) const { return turn(front_, static_cast<int>(s) - 2); }
    int x(int u, int v) const { return x_ + dx(dir(Side::right)) * u + dx(dir(Side::back)) * v; }
    int z(int u, int v) const { return z_ + dz(dir(Side::right)) * u + dz(dir(Side::back)) * v; }
    int y() const { return y_; }
    World& world() const { return *world_; }

    BlockId get(int u, int y, int v) const { return world_->get(x(u, v), y_ + y, z(u, v)); }
    void put(int u, int y, int v, BlockId block) const { world_->set(x(u, v), y_ + y, z(u, v), block); }
    void put(int u, int y, int v, const Mix& mix) const {
        const int wx = x(u, v), wz = z(u, v);
        world_->set(wx, y_ + y, wz, mix.at(wx, y_ + y, wz));
    }
    void put(int u, int y, int v, std::string_view state) const { put(u, y, v, world_->id(state)); }
    void put_if_air(int u, int y, int v, std::string_view state) const {
        if (get(u, y, v) == air) {
            put(u, y, v, state);
        }
    }

    // "name[facing=...,rest]" with the facing given in the building's own directions.
    std::string facing(std::string_view name, Side side, std::string_view rest = "") const {
        return std::format("{}[facing={}{}{}]", name, name_of(dir(side)), rest.empty() ? "" : ",", rest);
    }
    std::string axis(std::string_view name, Side along) const {
        const Dir d = dir(along);
        return std::format("{}[axis={}]", name, d == Dir::east || d == Dir::west ? "x" : "z");
    }

private:
    World* world_;
    int x_, y_, z_;
    Dir front_;
};
