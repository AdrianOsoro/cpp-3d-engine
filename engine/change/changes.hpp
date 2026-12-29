// The world is changed by deeds and by nothing else. A deed is what someone does at once: takes a stone away, or sets both
// halves of a door. It is plain data, and it is done within a step of the world, never between two. So the same land and the
// same list of deeds give the same world, on any machine and with any number of threads: enough to repeat a game, to check
// it, and one day to send it to other players.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/base/jobs.hpp"
#include "engine/voxel/cell_map.hpp"
#include "engine/voxel/section.hpp"

namespace engine {

struct Change {
    Int3 cell;
    CellId after = kEmpty;
    // What was there. In a deed that is asked for, kUnknown means "whatever it is". Anything else must be true, or the deed is
    // refused: two people cannot take the same stone.
    CellId before = kUnknown;
    std::uint64_t step = 0;  // when it was done; filled in then
    friend bool operator==(const Change&, const Change&) = default;
};

// All of it is done, or nothing: in memory, and in a save as well. There a deed across a border lies in two files, which could be
// torn apart in two ways: by an end between the two, and by copying them at different moments. See WorldSave for what stops both.
using Deed = std::vector<Change>;
Deed undo_of(std::span<const Change> done);  // undoing is a deed too

// The packed section at a place counted in sections, or nullptr where nothing is loaded. It is asked on one thread, and what
// it returned must stay where it is until the work is over.
using SectionSource = std::function<const PackedSection*(Int3)>;

// The cells as they are in the middle of the work, with all that was changed in it so far.
class CellsNow {
public:
    explicit CellsNow(SectionSource sections) : sections_(std::move(sections)) {}
    CellId at(Int3 cell);  // kUnknown where nothing is loaded

private:
    friend class DeedWorker;
    struct Section {
        const PackedSection* packed = nullptr;
        SectionReader reader;
        std::unordered_map<std::uint16_t, CellId> changed;  // by cell_index()
    };
    struct HashPlace {
        std::size_t operator()(Int3 p) const {
            constexpr std::uint64_t kMultiplier = 0x9e3779b97f4a7c15U;
            std::uint64_t mixed = static_cast<std::uint32_t>(p.x);
            for (const int next : {p.y, p.z}) {
                mixed = (mixed * kMultiplier ^ mixed >> 32) + static_cast<std::uint32_t>(next);
            }
            mixed *= kMultiplier;
            return static_cast<std::size_t>(mixed ^ mixed >> 32);
        }
    };
    Section& section_of(Int3 cell);

    SectionSource sections_;
    std::unordered_map<Int3, Section, HashPlace> open_;  // its entries never move
    Section* last_ = nullptr;
    Int3 last_place_;
};

// What the game knows about cells that belong together, and the engine does not: a door has two halves, a torch falls when its
// wall goes. The game writes one, for its own list of names.
class CellRules {
public:
    virtual ~CellRules() = default;
    // `change` has been made, and so have all other changes of its deed. Whatever has to follow goes into `more`: the cell and
    // what shall be there. Those changes are asked about in the same way, until nothing follows any more. Must depend on
    // nothing but the cells.
    virtual void follow(const Change& change, CellsNow& cells, std::vector<Change>& more) const = 0;
};

struct NewSection {
    Int3 place;  // counted in sections
    PackedSection cells;
    Int3 low, high;  // a box round the cells that differ, both included, 0..31: a neighbour is touched only if this touches its side
};

struct Outcome {
    // What was done, deed after deed, and in each what was asked for before what followed.
    std::vector<Change> done;
    std::vector<std::size_t> ends;     // where each deed ends in `done`; a refused one is empty
    std::vector<NewSection> sections;  // each once, by rising place; only those that differ now

    std::span<const Change> deed(std::size_t i) const {
        const std::size_t from = i == 0 ? 0 : ends[i - 1];
        return std::span(done).subspan(from, ends[i] - from);
    }
};

struct ChangeLimits {
    int top = 512;                      // nothing is built at this height or above
    std::size_t most_followers = 4096;  // of one deed; if there are more, its rules may never end, and it is refused
};

// Carries out deeds one after another. A deed is refused if a cell is not loaded, too high, or not what the deed says, and
// also if one of its followers cannot be done. `rules` may be nullptr. The land itself is not touched: what is new comes back
// in `sections`. The jobs only pack those, so the result never depends on the threads.
Outcome do_deeds(const SectionSource& sections, const CellRules* rules, std::span<const Deed> deeds, std::uint64_t step, const ChangeLimits& limits, Jobs& jobs);

}  // namespace engine
