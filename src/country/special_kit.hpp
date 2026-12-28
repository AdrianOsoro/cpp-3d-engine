// Tools shared by the builders of wonders and other special places, on top of the leisure kit: hills with paths up them,
// round walls and domes, long flights of steps, and buildings of several furnished floors.
#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "country/leisure_kit.hpp"

namespace special {

using namespace leisure;

// ---- Land ----

struct Slopes {
    Mix surface, rock, below;  // rock shows where the ground is steep
};
Slopes natural_slopes(const Plot& plot);
// Shapes the plot's land. Heights are above the site's level; the outer edge should stay near 0.
void shape(Plot& plot, const std::function<double(double u, double v)>& height, const Slopes& slopes, int steep = 2);
// A road or path along points in the air, cut into the land or banked up over it. Gentle slopes get half steps.
void lay_path(Plot& plot, const std::vector<P3>& line, double half_width, const Paving& paving, double bank = 1.2);
// The same line with its heights evened out, so that it never climbs faster than this.
std::vector<P3> over_land(const Plot& plot, const std::vector<P2>& line, double steepest = 0.5);

// ---- Shapes ----

void disc(const Plot& plot, double u, double v, double radius, int h, const Mix& mix);
// Between two radii, for heights from h0 to h1.
void ring(const Plot& plot, double u, double v, double inner, double outer, int h0, int h1, const Mix& mix);
// The upper half of a hollow ball resting on height h; `skip` leaves cells open.
void dome(const Plot& plot, double u, int h, double v, double radius, double tall, double thick, const Mix& shell,
          const std::function<bool(double du, double dh, double dv)>& skip = {});
// Steps going up from (u, v) with their lowest at h + 1, solid down to the land; `width` counts towards higher u or v.
void steps_up(Plot& plot, int u, int h, int v, Side up, int count, int width, std::string_view family, const Mix& below);
void ladder(const Plot& plot, int u, int v, int h0, int h1, Side wall);
// Half-block steps winding round an axis, 2 wide, clearing their headroom. Returns the angle it ended at.
double spiral(const Plot& plot, double u, double v, double radius, int h0, int h1, double from, std::string_view slab, bool clockwise = true);
// Half-block steps along the edge of a room, one wide, from the floor at height `floor` up through the next one. `from`
// is where it starts, in turns round the room from its low corner; returns where it ended.
double ring_stair(const Plot& plot, const Rect2& room, int floor, int storey, double from, std::string_view slab);
void hang_lamp(const Plot& plot, int u, int ceiling, int v, int drop, std::string_view lamp = "lantern[hanging=true]");

// A rowing boat seven long, floating with its floor at height h.
void rowing_boat(const Plot& plot, int u, int h, int v, bool along_u, std::string_view wood);

// ---- Rooms ----

enum class Room : std::uint8_t {
    none, office, lab, classroom, lecture, library, bedroom, dining, kitchen, store, lounge, gallery, salon, study, music, workshop, bath, control,
};
// Furnishes the free floor `area`, whose lowest free height is h. Doors stay clear, and there is always a way round.
void furnish(const Plot& plot, const Rect2& area, int h, int ceiling, Room kind, std::string_view wood, Rng& rng);

// ---- Buildings of several floors ----

enum class Top : std::uint8_t { flat, hip, mansard, none };

struct Building {
    Rect2 walls;       // outer faces; pilasters and cornices reach one block further
    int base = 0;      // height of the ground floor's own blocks
    int floors = 2;
    int storey = 5;    // from one floor to the next
    Top top = Top::flat;
    int bay = 4;
    bool wide_windows = false;
    bool corridor = true;            // down the middle, if the building is deep enough; otherwise rooms open into each other
    std::vector<Opening> doors;      // on the ground floor
    std::function<Room(int floor, int index)> rooms;
    int stair_slot = -1;             // counted in bays from the low end; -1 is the middle
};
struct Built {
    int roof;                        // height of the roof's lowest full layer
    std::vector<Rect2> free_rooms;   // those the plan called Room::none, on every floor
    std::vector<int> free_heights;   // and the lowest free height in each
};
Built build_storeys(Plot& plot, const Building& building, const Skin& skin, Rng& rng);

}  // namespace special
