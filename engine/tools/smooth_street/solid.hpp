// Puts shapes together from walls, beams, mouldings, arches and things turned on a lathe. What is made of one stuff becomes one shape.
#pragma once

#include <array>
#include <functional>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/tools/smooth_street/outline.hpp"
#include "engine/tools/smooth_street/stuffs.hpp"
#include "engine/view/shape.hpp"

namespace street {

using engine::Vec3;

// Where a front stands: x to the right along it, y up, z out of it to whoever looks at it. All three have length 1 and stand square to each other.
struct Front {
    Vec3 at, right{1, 0, 0}, up{0, 1, 0}, out{0, 0, 1};
    Vec3 operator()(float x, float y, float z) const { return at + right * x + up * y + out * z; }
    Vec3 way(float x, float y, float z) const { return right * x + up * y + out * z; }
    Front moved(float x, float y, float z) const { return {(*this)(x, y, z), right, up, out}; }
    Front turned_left(float radians) const;  // about its own "up": what looked at the viewer now looks to the right of the viewer
};
// A place by metres along the two streets and above the sea, and a front there that looks south down Swanston Street.
Vec3 spot(double along_flinders, double along_swanston, double height);
Front standing(double along_flinders, double along_swanston, double height);
// From `from` to `to` on the map, as an outline goes: it looks away from the inside.
Front front_along(Point from, Point to, double height);

struct Solid {
    std::array<engine::Shape, kStuffs> shapes;
    engine::Shape& of(Stuff stuff) { return shapes[static_cast<std::size_t>(stuff)]; }
    void add(const Solid& other);
    std::size_t triangles() const;
};

// Flat and convex, anticlockwise as one sees it. The picture stands upright on what is steep, and lies along the streets on what is flat.
void face(Solid& to, Stuff stuff, std::span<const Vec3> corners);
void face(Solid& to, Stuff stuff, std::initializer_list<Vec3> corners);
// With a picture of its own once across it: for clocks, boards and signs. From its lower left, anticlockwise.
void picture(Solid& to, Stuff stuff, const std::array<Vec3, 4>& corners, std::array<float, 4> part = {0, 0, 1, 1});

enum : unsigned { kNoBack = 1, kNoBottom = 2, kNoTop = 4, kNoSides = 8 };
void box(Solid& to, Stuff stuff, const Front& front, Vec3 low, Vec3 high, unsigned without = 0);
// The walls of an outline, and its flat roof.
void walls(Solid& to, Stuff stuff, std::span<const Point> outline, double low, double high);
void lid(Solid& to, Stuff stuff, std::span<const Point> outline, std::span<const Line> holes, double height, bool looks_up = true);

// A hole in a wall: a door, a window. With `rise` its top is an arch, so high above where it begins, which may be half a circle or flatter.
struct Hole {
    float left, right, low, high;  // `high`: of the top of the arch
    float rise = 0;
};
// A wall from 0, 0 to `wide`, `high` with holes, and in each hole its four sides, `deep` metres back. Nothing is put into the holes.
void pierced(Solid& to, Stuff wall, Stuff sides, const Front& front, float wide, float high, std::span<const Hole> holes, float deep);
// The same rounding as the top of a hole has, as points from left to right.
std::vector<std::array<float, 2>> arch_of(const Hole& hole, int parts = 0);
// A flat pane that fills a hole, `back` metres behind the wall.
void pane(Solid& to, Stuff stuff, const Front& front, const Hole& hole, float back);
// A band of stone round the top of an arch, `thick` high and standing out by `out`, with so many wedges, or smooth.
void arch_band(Solid& to, Stuff stuff, const Front& front, const Hole& hole, float thick, float out, int wedges = 0);

using Profile = std::vector<std::array<float, 2>>;  // how far out, how high: from below upwards
// Draws a profile along a path that lies flat, mitred at its corners. It stands out to the right of whoever walks along the path, as walls do along an outline.
void moulding(Solid& to, Stuff stuff, std::span<const Point> path, bool closed, double height, const Profile& profile);
// Turns a profile (distance from the middle, height) about the front's "up". `parts` go all the way round; `from` and `part`: only a piece of it, in rounds.
void turned(Solid& to, Stuff stuff, const Front& front, const Profile& profile, int parts, bool smooth = true, float from = 0, float part = 1);
// A round bar from one place to another.
void bar(Solid& to, Stuff stuff, Vec3 from, Vec3 into, float radius, int parts = 8);
// Several bars in a row, as a wire that hangs or a bent pipe.
void bars(Solid& to, Stuff stuff, std::span<const Vec3> path, float radius, int parts = 6);
// A spire: so many sides, from a ring of this radius to a point.
void spire(Solid& to, Stuff stuff, const Front& front, float radius, float high, int sides, float turned_by = 0, float top_radius = 0);

}  // namespace street
