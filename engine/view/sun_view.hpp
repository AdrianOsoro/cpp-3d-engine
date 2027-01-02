// The world as the sun sees it: what it does not see lies in the shadow. Its pictures (shadow maps) lie round the eye, each
// four times as wide as the one before. This file only says where they lie and when one has to be drawn anew.
//
// Why round the eye, and not only where the player looks: turning the head then changes nothing, a tower behind the player is
// in the picture anyway, and a picture can be used for many frames. The land hardly changes, so most frames draw none at all.
//
// A map is a floor plan. Everything is slid along the sun's rays down to the ground, and what comes to lie at one point there lies
// on one ray. The map holds how far along the ray the first thing is; whatever is further lies in its shadow. Usually one turns
// such a map so that it faces the sun. Not turned, it suits blocks better: their edges run along its rows and columns, so the
// edges of their shadows are straight lines and not stairs. (If the sun stands so low that it meets walls more than the ground,
// the map lies on the wall instead.)
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "engine/base/maths.hpp"

namespace engine {

inline constexpr float kSunWide = 0.004654F;  // half of the sun's disc, in radians

enum class ShadowQuality : std::uint8_t { off, normal, fine };

inline constexpr std::size_t kMostSunMaps = 4;
struct SunRules {
    std::size_t maps = 0;
    int texels = 1;                             // along each side of a map
    std::array<double, kMostSunMaps> radius{};  // metres from a map's middle to its rim
    double texel(std::size_t map) const { return 2 * radius[map] / texels; }  // metres. 1/64, 1/16 and so on, to fit the blocks
};
SunRules sun_rules(ShadowQuality quality);

// What moves has maps of its own: they are drawn anew for each picture, and those of the land stay as they are. The first one is small and
// four times as fine as the next, for things may stand at any angle, and an edge aslant of the map's rows shows its texels as teeth. The
// others are as wide as the first ones of the land. People throw shadows as far as the last map reaches, about 80 m; further away they are a few pixels.
inline constexpr std::size_t kMovingMaps = 3;
SunRules moving_sun_rules(ShadowQuality quality);

// A rectangle on a map, from the eye, that the shadows of some things cannot leave. Empty at first.
struct SunArea {
    std::array<float, 2> low{1, 1}, high{-1, -1};
    bool empty() const { return low[0] > high[0]; }
};

// Shares of a map's radius, counted from the eye. Up to `kWhole` only this map is used, from there it fades into the next one,
// and from `kGone` on it is not looked at any more. What is left to its rim is room for the eye to move before it is drawn anew.
inline constexpr double kWhole = 0.72, kGone = 0.88;
inline constexpr std::array<double, kMostSunMaps> kMayMove{0.1, 0.1, 0.1, 0.04};  // so far, by map. The last one: see coarse_casters_within()
// A wide map holds millions of triangles, too many for the time of one picture. So it is drawn in portions of so many, by map, one
// portion for each picture, while the old map is still in use. That is about 0.7 ms on a small card. The first map has few, but large ones.
inline constexpr std::array<std::size_t, kMostSunMaps> kPortion{30'000, 250'000, 400'000, 400'000};
inline constexpr double kDeep = 2;  // a map reaches so many radii towards the sun and away from it

// Where a place comes to lie on the map: dot(place, right) and dot(place, up), and dot(place, away) is how far along the rays it
// is. In doubles: 300 km from the middle floats would be centimetres off.
struct SunAxes {
    Place right, up, away;
    Vec3 to_sun;  // what they were made for
    // Two sorts of lit face stand upright on the map. How much further away such a face gets for each metre to the right, or up.
    // The third sort lies flat on it, so there it is 0.
    float steep_right = 0, steep_up = 0;
    explicit SunAxes(Vec3 to_sun);
    Place seen(Place from, Place to) const;  // the way from one to the other as it is on the map: right, up, away
    Place place(Place seen) const;           // and back, from the middle of the world
    double stretch() const;                  // how much longer a way can be on the map than in the world
};

// Where the middle of a map belongs for this eye. Always a whole number of texels from the middle of the world: so when the map
// moves on, each point of the land stays in the same place within its texel, and the edges of shadows do not crawl.
Place sun_map_middle(const SunAxes& axes, const SunRules& rules, std::size_t map, Place eye);

// How far the eye has gone from a map's middle: from 1 on the map no longer reaches far enough.
double sun_map_left(const SunAxes& axes, const SunRules& rules, std::size_t map, Place middle, Place eye);

// Whether a box may throw a shadow onto what this map shows. What lies nearer to the sun counts, however far away it is.
bool sun_map_sees(const SunAxes& axes, const SunRules& rules, std::size_t map, Place middle, Place low, double edge);

// Makes the area larger, by the shadow of a box. `margin`: metres that the edge of a shadow is soft.
void add_to_area(SunArea& area, const SunAxes& axes, Place eye, Place low, double edge, double margin);

// Which maps to draw next, so that a frame seldom has to draw more than one.
struct SunTurn {
    std::size_t map = 0;
    SunAxes axes{Vec3{0, 1, 0}};
    Place middle;
    bool at_once = false;  // the map as it is cannot be used any more. If not, there is time to draw it in portions
    bool moved = false;    // it, or the sun. If not, it has to be drawn only if its casters really have changed
};
class SunTurns {
public:
    struct Map {
        std::optional<Place> middle;  // where it was drawn; nothing if it never was
        SunAxes axes{Vec3{0, 1, 0}};  // and for which sun. The sun may have moved on since then: a map is only right with its own
        bool changed = false;         // what throws shadows there may have changed since then
        int waited = 0;               // frames since then
    };
    void casters_changed();
    void forget(std::size_t map) { maps_[map] = {}; }  // it has to be drawn anew
    void forget_all() { maps_ = {}; }
    // One more frame, with the sun where `axes` say. `busy`: only what has to be drawn at once. Puts the maps to be drawn now into `out` and returns how many. They count as
    // drawn from then on, so whoever cannot be sure of that asks a copy.
    std::size_t next(const SunAxes& axes, const SunRules& rules, Place eye, std::array<SunTurn, kMostSunMaps>& out, bool busy = false);
    const Map& map(std::size_t i) const { return maps_[i]; }

private:
    std::array<Map, kMostSunMaps> maps_{};
};

}  // namespace engine
