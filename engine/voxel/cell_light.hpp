// How light spreads from cell to cell: from the sky, and from cells that glow. A room without a window is dark, one with a door is
// bright at the door, and when a lamp goes out its light goes with it.
//
// Each cell has two levels from 0 to 45. A level falls by 3 from a cell to the next, and by 4 to one that lies slantwise, which is close to
// the true way of 4.24: without that a lamp would light a square that stands on its corner. Only the sky's 45 falls straight down without
// loss. So nothing reaches further than 15 cells, and a change costs only what lies that near.
//
//   CellLight light(looks, {8, 4, 8});
//   light.move({-4, 0, -4});
//   for (...) light.put(section, &packed);
//   light.spread();
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/section.hpp"

namespace engine {

class CellLight {
    using Levels = std::uint16_t;
    enum Channel : int { kGlow = 0, kSky = 8 };  // where the level stands in Levels
    static constexpr int kLevel = 255;

public:
    static constexpr int kStep = 3, kSlant = 4, kMost = 15 * kStep;

    // For a box of so many sections, each a power of two. Nothing in it is known yet, and that is as dark as rock.
    CellLight(const LookTable& looks, Int3 sections) : CellLight(std::make_shared<const LookTable>(looks), sections) {}
    CellLight(std::shared_ptr<const LookTable> looks, Int3 sections);
    // More names have looks now. Those of before must not have changed.
    void use(std::shared_ptr<const LookTable> looks) { looks_ = std::move(looks); }

    // From now on the box begins at this section. What leaves it is forgotten with the light that came from there; what is new is not known.
    // False: all is forgotten, for the box has moved up or down.
    bool move(Int3 low);
    Int3 low() const { return low_; }
    Int3 sections() const { return size_; }
    bool contains(Int3 section) const;

    // What lies in a section of the box, nullptr: nobody knows. Above the box is open sky.
    void put(Int3 section, const PackedSection* cells);
    void change(Int3 cell, CellId now);
    // Only after this are the levels right again. The result does not depend on the order of the changes, nor on what was there before.
    void spread();

    // 0 outside the box.
    int sky(Int3 cell) const { return level(cell) >> kSky; }
    int glow(Int3 cell) const { return level(cell) & kLevel; }

    // For painters: see LitTexels in view/lit_cells.hpp.
    void write(Int3 section, std::array<std::uint8_t, 4 * kSectionCells>& texels) const;

    // The sections whose cells or levels are others than when this was last asked for, in the order in which they lie.
    void take_changed(std::vector<Int3>& sections);

private:
    // What a cell is to light: a bit for each side it covers, and above them the light it gives.
    using Way = std::uint16_t;
    static constexpr Way kClosed = 63;
    struct Gone {
        std::uint32_t cell;
        int level;
    };

    Levels level(Int3 cell) const;
    std::uint32_t index(Int3 cell) const;
    std::size_t section_at(Int3 cell) const;  // in changed_
    Int3 place(std::uint32_t index) const;  // counted from the corner of the box
    // Calls take(other, loss, falls) for each cell round this one that is in the box; `falls`: it lies right below. `open`: only if light passes
    // from here to there, and it passes both ways. `shines`: this one glows, so its own sides do not count.
    template <bool kOpen, typename Take>
    void around(std::uint32_t cell, bool shines, Take take) const;
    Way way_of(CellId id) const;
    int own(std::uint32_t cell, Int3 at, Channel channel) const;
    void set(std::uint32_t cell, Channel channel, int level);
    void lose(std::uint32_t cell);
    void take_away(Channel channel);
    void give(Channel channel);

    std::shared_ptr<const LookTable> looks_;
    Int3 low_{}, size_, cells_;
    int z_shift_, y_shift_;
    // Where a cell lies in these depends only on its place in the world, not on where the box begins, so moving the box copies nothing.
    std::vector<Way> ways_;
    std::vector<Levels> levels_;
    std::vector<std::uint8_t> changed_;  // for each section
    std::array<std::vector<Gone>, 2> gone_;             // for each channel
    std::array<std::array<std::vector<std::uint32_t>, kMost + 1>, 2> gives_;  // the cells that may give to others, by level
    std::unique_ptr<Cells> work_;
};

}  // namespace engine
