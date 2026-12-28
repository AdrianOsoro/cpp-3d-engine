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

// The light of each section in `box`, in the box's own order. It looks at the sections one further on each side, and in each
// column up to `top`, from where on there is only sky. What is unknown gives no light. Cells that light cannot enter hold
// anything: nobody may look at them.
std::vector<PackedSection> light_sections(const LookTable& looks, const SectionAt& cells, Box3 box, int top, Jobs& jobs);

// The same for a coarser level (see view/levels.hpp). There lamps are too small to be left, so the light is taken over from
// the cells within: the brightest of the eight. Only what lies outside is worked out anew, because where a thin wall was
// lost a room is no longer closed.
struct Finer {
    const LookTable& looks;
    SectionAt cells, light;
};
std::vector<PackedSection> light_sections(const LookTable& looks, const SectionAt& cells, Box3 box, int top, Jobs& jobs, const Finer& finer);

}  // namespace engine
