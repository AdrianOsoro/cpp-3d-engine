// The light that surfaces throw on each other, as lines over a picture: where its probes are, what each of them says, and along which walls it is kept apart. For
// whoever wants to know why a place is as light as it is.
#pragma once

#include "engine/draw/debug_lines.hpp"
#include "engine/view/light_probes.hpp"

namespace engine {

struct ProbeLinesRules {
    bool probes = true;   // a cross for each, in the colour of the light that it gets from all sides; a small dark red one counts for nothing, as it lies within something
    bool grids = true;    // the edges of the fine grid, white, and of the coarse one, grey
    bool walls = true;    // where a wall cuts a cube of eight probes: its plane within the cube, orange
    float bright = 1;     // so many times the light is shown
};
void draw_probes(DebugLines& lines, const LightProbes& light, const ProbeLinesRules& rules);

}  // namespace engine
