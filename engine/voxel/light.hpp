// Light in the cells: how much of the sky and how much of the lamps reaches each cell, and which cells lie outside, that is
// where one can go from under the open sky without passing a wall, a window or a door. The rest are closed rooms.
//
// Light from the sky falls straight down unweakened until something is in its way. From there, and from each lamp, it goes to
// the six cells around and loses one with every step. So it reaches no further than 14 cells, and the light of a section
// depends only on the sections touching it and on those above. That is why there is no state here to be kept right: the
// light of any box of sections is worked out from the cells alone, on any number of threads, in any order of loading.
// When a neighbour arrives that was unknown before, or cells change, ask again for the sections beside it (and below).
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/base/jobs.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/section.hpp"

namespace engine {

// The light of a cell as one number, so that a PackedSection can hold it like any other cells: most sections are all bright
// or all dark, and take no bytes.
constexpr std::uint16_t light_in_cell(int sky, int lamp, bool outside) { return static_cast<std::uint16_t>(sky | lamp << 4 | (outside ? 0x100 : 0)); }
constexpr int sky_of(unsigned light) { return static_cast<int>(light & 15); }
constexpr int lamp_of(unsigned light) { return static_cast<int>(light >> 4 & 15); }
constexpr bool is_outside(unsigned light) { return (light & 0x100) != 0; }
inline constexpr std::uint16_t kDaylight = light_in_cell(kFullLight, 0, true);

// Which section is at a place, counted in sections; one that is all kUnknown where nothing is known. Called on all threads.
using SectionAt = std::function<const PackedSection&(Int3)>;

// What is known about the light before the work begins.
struct LightStart {
    // Light worked out earlier for the same cells, when less was known around them, or halve_light() of a finer level. It may
    // be too dark, never too bright. Starting from it is much quicker than starting in the dark.
    SectionAt light;
    // Take the light as it is, and find out only what lies outside.
    bool only_outside = false;
};

// The light of each section in `box`, in the box's own order. It looks at the sections one further on each side, and in each
// column up to `top`, from where on there is only sky. What is unknown gives no light. Cells that light cannot enter hold
// anything: nobody may look at them.
std::vector<PackedSection> light_sections(const LookTable& looks, const SectionAt& cells, Box3 box, int top, Jobs& jobs, const LightStart& start = {});

// Light for a coarser level (see view/levels.hpp), one eighth of a section at a time like halve(). Lamps are too small to be
// left there, so each coarse cell takes over the brightest light of the eight cells within. What lies outside is not taken
// over but has to be worked out with the coarse cells: where a thin wall was lost, a room is no longer closed.
void halve_light(const LookTable& looks, CellsView cells, CellsView light, Int3 corner, CellsSpan coarse);

}  // namespace engine
