// Tools shared by the builders of leisure sites: a site's own coordinates, and the small things that stand on all of
// them, such as paths, lamps, benches, cars, trees and simple halls.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "building/frame.hpp"
#include "building/style.hpp"
#include "country/atlas.hpp"
#include "country/sites.hpp"
#include "detail/nature.hpp"

namespace leisure {

struct P2 {
    double u, v;
};
struct P3 {
    double u, h, v;
};

// What a column is used for. Grass and trees only fill what is still free.
// A lawn may carry grass and flowers, but nothing larger.
enum class Cover : std::uint8_t { free, path, built, water, planted, lawn };

struct Rect2 {
    int u0, v0, u1, v1;  // both corners included
    int width() const { return u1 - u0 + 1; }
    int depth() const { return v1 - v0 + 1; }
    int mid_u() const { return (u0 + u1) / 2; }
    int mid_v() const { return (v0 + v1) / 2; }
    bool contains(int u, int v) const { return u >= u0 && u <= u1 && v >= v0 && v <= v1; }
    Rect2 inset(int by) const { return {u0 + by, v0 + by, u1 - by, v1 - by}; }
};

// A site seen from the road in front of it: u from left to right, v away from the road, and h above the ground, whose
// own top block is h = 0. A mirrored view swaps left and right.
class Placing {
public:
    Placing(const Site& site, std::string_view name, bool may_mirror = true);

    int width() const { return width_; }
    int depth() const { return depth_; }
    const Site& site() const { return site_; }
    std::uint64_t seed() const { return seed_; }

    int x(int u, int v) const { return ox_ + ux_ * turned(u) + vx_ * v; }
    int z(int u, int v) const { return oz_ + uz_ * turned(u) + vz_ * v; }
    int y(int h) const { return site_.ground + h; }
    // Where a place in the world lies on the plot.
    P2 local(double x, double z) const;
    Dir dir(Side side) const;
    bool inside(int u, int v) const { return u >= 0 && v >= 0 && u < width_ && v < depth_; }

protected:
    int turned(int u) const { return mirrored_ ? width_ - 1 - u : u; }

    Site site_;
    int width_, depth_;
    int ox_, oz_, ux_, uz_, vx_, vz_;
    bool mirrored_;
    std::uint64_t seed_;
};

// The same, with what has been built there so far. Nothing can be put outside the site.
class Plot : public Placing {
public:
    Plot(World& world, const Atlas& atlas, const Site& site, std::string_view name, bool may_mirror = true);

    World& world() const { return *world_; }
    const Atlas& atlas() const { return *atlas_; }
    Climate climate() const { return climate_; }

    BlockId id(std::string_view state) const { return world_->id(state); }
    BlockId get(int u, int h, int v) const { return inside(u, v) ? world_->get(x(u, v), y(h), z(u, v)) : air; }
    void put(int u, int h, int v, BlockId block) const {
        if (inside(u, v)) {
            world_->set(x(u, v), y(h), z(u, v), block);
        }
    }
    void put(int u, int h, int v, std::string_view state) const { put(u, h, v, id(state)); }
    void put(int u, int h, int v, const Mix& mix) const { put(u, h, v, mix.at(x(u, v), y(h), z(u, v))); }
    template <typename What>
    void put_if_air(int u, int h, int v, const What& what) const {
        if (get(u, h, v) == air) {
            put(u, h, v, what);
        }
    }
    void fill(int u0, int h0, int v0, int u1, int h1, int v1, const Mix& mix) const;
    void fill(int u0, int h0, int v0, int u1, int h1, int v1, std::string_view state) const { fill(u0, h0, v0, u1, h1, v1, Mix(id(state))); }
    void clear(int u0, int h0, int v0, int u1, int h1, int v1) const { fill(u0, h0, v0, u1, h1, v1, Mix(air)); }

    // The ground may be raised or dug out; everything that stands on it asks for its height.
    int top(int u, int v) const { return inside(u, v) ? top_[index(u, v)] : 0; }
    void set_top(int u, int v, int h, const Mix& surface, const Mix& below);
    Cover cover(int u, int v) const { return inside(u, v) ? cover_[index(u, v)] : Cover::built; }
    void mark(int u, int v, Cover cover) {
        if (inside(u, v)) {
            cover_[index(u, v)] = cover;
        }
    }
    void mark(const Rect2& r, Cover cover);
    bool all_free(const Rect2& r) const;

    // Block states that point somewhere, given in the plot's own directions.
    std::string facing(std::string_view name, Side side, std::string_view rest = "") const;
    std::string stairs(std::string_view family, Side up, bool upside_down = false) const;
    std::string axis(std::string_view name, bool along_u) const;
    // `partner` is the side on which the other half of a double door stands.
    void door(int u, int h, int v, Side in, std::string_view wood, const Side* partner = nullptr) const;
    void bed(int u, int h, int v, Side head, std::string_view colour) const;
    void ivy(int u, int h, int v) const;  // on whatever wall is next to this cell

private:
    std::size_t index(int u, int v) const { return static_cast<std::size_t>(v) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(u); }

    World* world_;
    const Atlas* atlas_;
    Climate climate_;
    std::vector<int> top_;
    std::vector<Cover> cover_;
};

// ---- Ground and paths ----

// The land's own surface in this climate, and what lies under it.
Mix soil(const Plot& plot);
Mix subsoil(const Plot& plot);

std::vector<P2> curve(const std::vector<P2>& through, bool closed = false, double step = 0.5);
std::vector<P3> curve(const std::vector<P3>& through, bool closed = false, double step = 0.4);

struct Paving {
    Mix middle, edge;  // the edge is the outermost block on each side
    std::string slab;  // for gentle slopes; empty if there is none
};
Paving gravel_path(World& world);
Paving brick_path(World& world);
Paving stone_path(World& world);
Paving asphalt(World& world);

void pave(Plot& plot, const Rect2& area, const Paving& paving);
void pave_disc(Plot& plot, double u, double v, double radius, const Paving& paving);
void pave_along(Plot& plot, const std::vector<P2>& line, double half_width, const Paving& paving);
// Finds and paves a way round everything that is built, planted or wet. False if there is none.
bool pave_way(Plot& plot, P2 from, P2 to, double half_width, const Paving& paving);
// Joins the site to the road it lies near, starting from (u, 0). Follows the land outside the site.
void build_drive(Plot& plot, int u, double half_width, const Paving& paving);
// A pool or pond wherever `inside` says, `deep` blocks down, with its surface level with the ground.
template <typename Inside>
void dig_water(Plot& plot, const Rect2& area, int deep, const Mix& bed, Inside inside) {
    const BlockId water = plot.id("water[level=0]");
    for (int v = area.v0; v <= area.v1; ++v) {
        for (int u = area.u0; u <= area.u1; ++u) {
            if (inside(u, v)) {
                for (int h = -deep; h < 0; ++h) {
                    plot.put(u, h, v, water);
                }
                plot.put(u, 0, v, water);
                plot.put(u, -deep - 1, v, bed);
                plot.mark(u, v, Cover::water);
            }
        }
    }
}

// ---- Plants ----

enum class Plant { oak, birch, spruce, pine, cypress, cherry, willow, acacia, palm, dead, bush };
void plant(Plot& plot, int u, int v, Plant kind, Rng& rng);
// What suits the climate.
Plant common_tree(Climate climate, Rng& rng);
// Grass, flowers and scattered trees on all free ground. `trees` is the chance for each 5 x 5 square.
void plant_rest(Plot& plot, double trees, double grass = 0.22, double flowers = 0.05);
void hedge(Plot& plot, int u0, int v0, int u1, int v1, int height = 1);
void flower_bed(Plot& plot, const Rect2& area, Rng& rng);

// ---- Things ----

void lamp(Plot& plot, int u, int v, std::string_view post = "dark_oak_fence", int height = 3);
void bench(Plot& plot, int u, int v, Side faces, std::string_view wood = "spruce", int length = 3);
void picnic_table(Plot& plot, int u, int v, bool along_u, std::string_view wood = "spruce");
void bin(Plot& plot, int u, int v);
void flag(Plot& plot, int u, int v, int height, std::string_view colour, std::string_view second);
void fence_line(Plot& plot, int u0, int v0, int u1, int v1, std::string_view fence);
void fence_round(Plot& plot, const Rect2& area, std::string_view fence);
enum class Vehicle { car, van, pickup, truck, bus };
// Parked with its nose towards `nose`; (u, v) is its middle. Cars take 3 x 5, vans 3 x 6, trucks and buses 3 x 11.
void vehicle(Plot& plot, int u, int v, Side nose, Vehicle kind, std::string_view colour);
std::string_view car_colour(Rng& rng);
void car_park(Plot& plot, const Rect2& area, double full, Rng& rng, bool rows_along_u = true);
void kiosk(Plot& plot, int u, int v, Side faces, std::string_view colour, std::string_view second, Rng& rng);  // 5 x 5 round (u, v)
void parasol(Plot& plot, int u, int v, std::string_view colour);
void campfire_ring(Plot& plot, int u, int v, Rng& rng, bool lit = true);
void washing_line(Plot& plot, int u, int v, int length, bool along_u, Rng& rng);
// A straight run of blocks between two points in the air.
void beam(const Plot& plot, P3 from, P3 to, const Mix& what);

// ---- Camping and play ----

enum class Tent { ridge, big_ridge, dome, bell, yurt, tarp };
// How much room it takes: across its front and from front to back.
std::pair<int, int> size_of(Tent kind);
// Fills `room`, which must be of that size (turned when it faces left or right), with its door towards `faces`.
void tent(Plot& plot, const Rect2& room, Side faces, Tent kind, std::string_view colour, std::string_view second, Rng& rng);
// A caravan or motorhome, 3 wide and 7 or 9 long, with its long side and awning towards `faces`: 6 deep in all.
void camper(Plot& plot, const Rect2& room, Side faces, bool motor, std::string_view colour, Rng& rng);
void playground(Plot& plot, const Rect2& area, Rng& rng);
void canoe(Plot& plot, int u, int h, int v, bool along_u, std::string_view colour);

// The free rectangle nearest to a wished place, with `margin` free blocks round it; nothing if there is none within `most`.
std::optional<Rect2> free_spot(const Plot& plot, int across_u, int across_v, P2 wish, int margin, double most);

// ---- Buildings ----

struct Skin {
    Mix wall, plinth;
    std::string post;           // a full state for the pilasters
    std::string trim, roof;     // families such as "spruce", "stone_brick": "_stairs" and "_slab" must exist
    Mix roof_fill;
    std::string floor, wood, glass = "glass_pane";
};
Skin make_skin(World& world, std::string_view name);  // "chalet", "brick", "stone", "white", "sandstone", "barn", "dark", "modern"

enum class Cap { gable, flat, hip };
struct Opening {
    Side side;
    int at;          // counted along that wall from its low corner
    int wide = 1;    // 1 or 2 is a door, more an open arch
};
struct Hall {
    Rect2 walls;     // outer faces of the walls; pilasters and eaves reach one block further
    int height = 5;  // of the walls
    Cap cap = Cap::gable;
    bool ridge_along_u = true;
    bool steep = false;
    std::vector<Opening> openings;
    int bay = 4;
    bool windows = true;
    bool ceiling_lights = true;
};
// One open room under a roof. The inside is left empty for the caller, except for lamps.
void build_hall(Plot& plot, const Hall& hall, const Skin& skin);
// A furnished house of the city's kind on part of the plot, facing `front`. It needs one free block around it.
void build_lodge(Plot& plot, const Rect2& lot, Side front, const Style& style, Rng& rng);
Style lodge_style(World& world, std::string_view name, int floors_low, int floors_high);

// A round tower with a solid wall; the inside is hollow from the ground up.
void round_tower(Plot& plot, int u, int v, double radius, int from_h, int to_h, const Mix& wall);
// A pointed roof from height h upwards, in two colours that alternate round it if `second` is given.
void spire(Plot& plot, int u, int v, double radius, int h, int height, const Mix& first, const Mix& second);
// A solid ball or egg, for statues, rocks and domes.
void egg(const Plot& plot, P3 middle, double ru, double rh, double rv, const Mix& what);
// Rows of rails that lead people to and fro. They enter at one front corner and leave at the back.
void queue_lanes(Plot& plot, const Rect2& area, std::string_view rail);

// Takes away blocks that hang in the air within a part of the plot, and returns how many.
int drop_loose(Plot& plot, const Rect2& area, int from_h, int to_h);

}  // namespace leisure
