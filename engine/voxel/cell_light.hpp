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
    void use(std::shared_ptr<const LookTable> looks);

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

    // Whether nothing in this section of the box is solid or glows, and the whole light of the sky reaches every cell.
    bool has_whole_sky(Int3 section) const;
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

    static constexpr std::uint8_t kTakesNone = 200;  // more than any light, and with a step added still a byte
    // A byte for each cell of a section and of one layer all round it, and round that again some that are never written.
    struct Brick {
        static constexpr std::uint32_t kEdge = kSectionEdge + 2;
        static constexpr std::size_t kAtOnce = 48;  // what vectors take of a row, a little more than kEdge
        static constexpr std::size_t kWide = kAtOnce + 2, kHigh = kEdge + 2;
        std::array<std::uint8_t, kHigh * kHigh * kWide> bytes{};
        std::uint8_t* row(std::uint32_t y, std::uint32_t z) { return bytes.data() + (std::size_t{y + 1} * kHigh + (z + 1)) * kWide + 1; }  // -1 too
    };
    struct Work {
        Work() { takes.bytes.fill(kTakesNone); }
        Cells cells;
        Brick has, takes;
        std::array<std::array<std::uint32_t, Brick::kEdge>, Brick::kEdge> rows;  // where each row of a brick begins in levels_
        std::uint32_t west, east;  // the steps from there to the cells before and after it
    };

    Levels level(Int3 cell) const;
    std::uint32_t index(Int3 cell) const;
    std::size_t section_at(Int3 section) const;  // in changed_, and with its kSectionCells cells in ways_ and levels_
    int level_at(std::uint32_t cell, Channel channel) const { return levels_[cell] >> channel & kLevel; }
    // How far the index goes to the next cell on each side; 0: that would be outside the box. It jumps between sections.
    std::array<std::uint32_t, 6> steps_from(std::uint32_t cell) const;
    void find_beyond();  // for where the box is now
    int own(std::uint32_t cell, Channel channel) const;
    void set(std::uint32_t cell, Channel channel, int level);
    void lose(std::uint32_t cell);
    void take_away(Channel channel);
    void let_sky_fall(Int3 section);
    bool look_round(Int3 section, Channel channel);
    void find_givers(Int3 section, Channel channel);
    void give(Channel channel);

    std::shared_ptr<const LookTable> looks_;
    Int3 low_{}, size_;
    // Where a cell lies in these depends only on its place in the world, not on where the box begins, so moving the box copies nothing. Section after section, for
    // that is how they are filled and read.
    std::vector<Way> ways_;
    std::vector<Levels> levels_;
    std::vector<std::uint8_t> changed_;  // for each section
    std::array<std::vector<Gone>, 2> gone_;             // for each channel
    std::array<std::array<std::vector<std::uint32_t>, kMost + 1>, 2> gives_;  // the cells that may give to others, by level
    std::vector<Int3> fresh_;  // sections that were dark when their cells came, and to which light has not come yet
    std::vector<Way> way_of_;  // by number
    std::vector<std::array<std::uint32_t, 6>> beyond_;  // for each section: the steps out of it, see steps_from()
    std::unique_ptr<Work> work_;
};

}  // namespace engine
