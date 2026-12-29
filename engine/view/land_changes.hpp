// Changing the land that a WorldLoader holds. Whoever walks there stands on the new cells at once, in the same step; the
// picture follows a frame or two later, and what is seen from far when there is time.
//
//   for (int i = steps.add(seconds); i > 0; --i) {
//       ...                                              // hands: changes.change({{cell, stone, kEmpty}})
//       ...                                              // bodies move
//       changes.end_step();
//   }
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/change/changes.hpp"
#include "engine/change/world_save.hpp"
#include "engine/view/loaded_land.hpp"
#include "engine/view/world_loader.hpp"

namespace engine {

using DeedNumber = std::uint64_t;  // counts from 1; 0 means that the deed was refused

class LandChanges {
public:
    // `save` notes what is to be saved; nullptr if nothing is. All that is given here must live longer.
    LandChanges(WorldLoader& loader, LoadedLand& land, WorldSave* save, Jobs& jobs, const ChangeLimits& limits = {})
        : loader_(loader), land_(land), save_(save), jobs_(jobs), limits_(limits) {}

    // Does a deed now, with all that follows from it: all or nothing. A new CellReader sees it when this returns; older ones
    // must not be used any more. Only within a step.
    DeedNumber change(std::span<const Change> deed);
    // Many at once, one after another, much quicker than one by one. Returns how many were done.
    std::size_t change_all(std::span<const Deed> deeds);
    // The opposite of a deed that was done. That is a deed with a number of its own, so undoing it does the first one again.
    // Refused if someone has changed those cells since, or if it is too long ago.
    DeedNumber undo(DeedNumber number);

    // What was changed by a deed, with what followed. Empty if it is too long ago.
    std::span<const Change> done(DeedNumber number) const;
    DeedNumber last() const { return first_past_ + past_.size() - 1; }  // 0 if there is none

    // At the end of every step: gives the new cells to the loader and to the save.
    void end_step();
    std::uint64_t step() const { return step_; }  // the present one

private:
    static constexpr std::size_t kRemembered = 4096;  // deeds

    const PackedSection* section(Int3 place) const;
    std::size_t carry_out(std::span<const Deed> deeds);

    WorldLoader& loader_;
    LoadedLand& land_;
    WorldSave* save_;
    Jobs& jobs_;
    ChangeLimits limits_;
    std::vector<NewSection> fresh_;  // of this step, by rising place; the loader does not know them yet
    std::vector<Change> done_;       // in this step
    std::deque<std::vector<Change>> past_;
    DeedNumber first_past_ = 1;
    std::uint64_t step_ = 0;
};

}  // namespace engine
