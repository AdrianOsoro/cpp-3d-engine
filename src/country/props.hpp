// Things people put down beside roads, and simple modern buildings, all in a plot's own directions.
#pragma once

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include "core/noise.hpp"
#include "core/world.hpp"

enum class Way : int { ahead = 0, right = 1, back = 2, left = 3 };

// A place with a direction: u counts blocks ahead, v blocks to the right of that, h blocks above its ground.
class Plot {
public:
    Plot(World& world, int x, int y, int z, Dir ahead) : world_(&world), x_(x), y_(y), z_(z), ahead_(ahead) {}

    World& world() const { return *world_; }
    Dir dir(Way way) const { return turn(ahead_, static_cast<int>(way)); }
    int x(int u, int v) const { return x_ + dx(ahead_) * u + dx(turn(ahead_, 1)) * v; }
    int z(int u, int v) const { return z_ + dz(ahead_) * u + dz(turn(ahead_, 1)) * v; }
    int y() const { return y_; }
    // The same plot seen from another place and direction.
    Plot at(int u, int h, int v, Way ahead = Way::ahead) const { return {*world_, x(u, v), y_ + h, z(u, v), dir(ahead)}; }

    BlockId get(int u, int h, int v) const { return world_->get(x(u, v), y_ + h, z(u, v)); }
    void put(int u, int h, int v, BlockId block) const { world_->set(x(u, v), y_ + h, z(u, v), block); }
    void put(int u, int h, int v, std::string_view state) const { put(u, h, v, world_->id(state)); }
    void put(int u, int h, int v, const char* state) const { put(u, h, v, std::string_view(state)); }
    void put(int u, int h, int v, const std::string& state) const { put(u, h, v, std::string_view(state)); }
    void put(int u, int h, int v, const Mix& mix) const { put(u, h, v, mix.at(x(u, v), y_ + h, z(u, v))); }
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
    std::string facing(std::string_view name, Way way, std::string_view rest = "") const {
        return std::format("{}[facing={}{}{}]", name, name_of(dir(way)), rest.empty() ? "" : ",", rest);
    }
    std::string axis(std::string_view name, Way along) const {
        const Dir d = dir(along);
        return std::format("{}[axis={}]", name, d == Dir::east || d == Dir::west ? "x" : "z");
    }

    // Tells the automatic checks that a building stands here.
    void note(int u0, int v0, int u1, int v1, std::string what) const {
        const int ax = x(u0, v0), az = z(u0, v0), bx = x(u1, v1), bz = z(u1, v1);
        world_->notes().building(std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz), y_, std::move(what));
    }

private:
    World* world_;
    int x_, y_, z_;
    Dir ahead_;
};

// Every vehicle stands on the plot's ground with its nose ahead and its near left wheel at u = 0, v = 0.
void parked_car(const Plot& plot, std::string_view colour);    // 5 long, 3 wide
void parked_truck(const Plot& plot, std::string_view colour);  // 16 long, 3 wide
void parked_coach(const Plot& plot, std::string_view colour);  // 12 long, 3 wide
std::string_view car_colour(Rng& rng);

void lamp_post(const Plot& plot, int height, Way arm);
void bench(const Plot& plot);            // 3 long; whoever sits on it looks ahead
void picnic_table(const Plot& plot);     // 3 by 3
void litter_bin(const Plot& plot);
void parking_row(const Plot& plot, int bays, double filled, Rng& rng);  // bays 4 wide side by side along u, noses to the right

// Two rows of pumps under a flat roof, 26 long and 14 wide.
void fuel_canopy(const Plot& plot, std::string_view brand);
void price_sign(const Plot& plot, std::string_view brand);

struct HallLook {
    std::string wall = "white_concrete";
    std::string frame = "gray_concrete";
    std::string floor = "polished_andesite";
    std::string trim = "red_concrete";
};
// A low flat-roofed hall from the plot's origin, `length` ahead and `width` to the right, with a glass front on the left
// side and doors in the middle of it. Empty inside but lit.
void glass_hall(const Plot& plot, int length, int width, int height, const HallLook& look);
void furnish_shop(const Plot& plot, int length, int width);        // same corner and size as the hall round it
void furnish_restaurant(const Plot& plot, int length, int width);
void furnish_toilets(const Plot& plot, int length, int width);
