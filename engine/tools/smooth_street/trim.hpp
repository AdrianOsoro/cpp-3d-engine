// What fronts are trimmed with: windows in their frames, balustrades, columns, clocks. All of it stands on a Front.
#pragma once

#include <span>

#include "engine/tools/smooth_street/solid.hpp"

namespace street {

// The glass of a window, `back` metres behind the wall, with one room of many behind it if it is glass of that kind.
void glass(Solid& to, Stuff stuff, const Front& front, const Hole& hole, float back);
// A window in a hole: glass `back` metres behind the wall, a frame round it, and so many bars across and down.
struct Sash {
    Stuff frame, glass;
    int columns = 2, rows = 2;
    float back = 0.22F, wide = 0.07F, bar = 0.035F;
};
void sash(Solid& to, const Front& front, const Hole& hole, const Sash& how);
// A sill that stands out under a hole.
void sill(Solid& to, Stuff stuff, const Front& front, const Hole& hole, float out = 0.14F, float high = 0.14F);
// What rain has carried down the wall, from `top` so far down; or with a length below 0 what has splashed up from there.
void streaks(Solid& to, const Front& front, float left, float right, float top, float down, float out = 0.012F);
// From `left` to `right`, standing on `low`: a rail below, small turned posts, a rail above.
void balustrade(Solid& to, Stuff stuff, const Front& front, float left, float right, float low, float high, float middle);
// Round, with a foot and a head. `front` stands at its foot.
void column(Solid& to, Stuff shaft, Stuff ends, const Front& front, float radius, float high);
// A row of small blocks under a cornice.
void dentils(Solid& to, Stuff stuff, const Front& front, float left, float right, float low, float high, float out, float apart);
// A clock on a wall, its middle where `front` is, showing this time.
void clock(Solid& to, const Front& front, float radius, double hour, Stuff ring);
// A piece of wall between two places that stands out by `out`, with its sides and top.
void slab(Solid& to, Stuff stuff, const Front& front, float left, float right, float low, float high, float out);

inline const Profile kCorniceLine{{0, 0}, {0.10F, 0.05F}, {0.14F, 0.20F}, {0.34F, 0.30F}, {0.40F, 0.44F}, {0.78F, 0.52F}, {0.84F, 0.74F}, {0.92F, 0.80F}, {0.92F, 0.90F}, {0, 1.0F}};
inline const Profile kStringLine{{0, 0}, {0.08F, 0.03F}, {0.16F, 0.12F}, {0.16F, 0.24F}, {0, 0.30F}};
Profile sized(const Profile& profile, float out, float high);

}  // namespace street
