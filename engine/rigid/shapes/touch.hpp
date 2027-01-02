// Where two shapes touch. Only geometry: no speeds, no forces.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include "engine/base/rotation.hpp"

namespace engine::rigid {

class Hull;
struct LastSearch;

enum class Shape : std::uint8_t { box, ball, capsule, hull };

// The faces of a box: the side it looks to, along x, y, z.
enum Face : std::uint8_t { kEast = 1, kWest = 2, kUp = 4, kDown = 8, kSouth = 16, kNorth = 32 };

struct Solid {
    Shape shape = Shape::box;
    // Faces against which something else lies flush, as between neighbouring blocks. Nothing can come from there, so nothing is ever
    // pushed that way. Without this a crate that slides over a floor of blocks catches on seams that nobody can see.
    std::uint8_t covered = 0;
    Vec3 half{0.5f, 0.5f, 0.5f};  // half of each edge; of a ball x is the radius. A capsule is a line along its y with a skin all
                                 // round: y is half the line, and x how thick the skin is. Of a hull as solid_of() says: the box round it
    const Hull* hull = nullptr;  // of Shape::hull, see hull.hpp. Who made it keeps it for as long as anybody has this; a body does, see Setup::hull
};

struct TouchPoint {
    Vec3 on_a, on_b;   // from the middle of each body
    float gap = 0;     // below 0: that deep inside each other
    std::uint32_t name = 0;  // the same corner has the same name in the next step, so that its force can be remembered
};
struct Touch {
    Vec3 away;  // from a to b, length 1
    int count = 0;
    std::array<TouchPoint, 4> point;
    bool full = false;  // it has more corners than outline.hpp holds, and some were left out
};

// How exactly is exactly enough. The lengths that say so are written down for bodies of a metre. Between a grain and a table they are smaller, between two houses
// larger, `by` times; but never less than `least` metres, or the rounding of a float so far from the middles would decide.
struct Fine {
    float by = 1, least = 0;
    constexpr float of(float metres) const { return std::max(metres * by, least); }
};

// Half as wide as the shape is along its own axes.
Vec3 outside(const Solid& solid);
float volume(const Solid& solid);

// Points whose gap is below `reach`. `b` lies at `offset` from a.
// `known`: of two of which one is a hull and the other a hull or a box, what was found a step ago, and gets what is found now. Then it is much quicker, and of two
// ways out that are nearly as good the one from before wins. It belongs to this pair in this order. See hull_known.hpp.
Touch touch(const Solid& a, Quat turn_a, const Solid& b, Quat turn_b, Vec3 offset, float reach, Fine fine = {}, LastSearch* known = nullptr);

}  // namespace engine::rigid
