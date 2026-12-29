// What a player does with their hands: take a cell away, put one down, pick the kind that is looked at, open and shut. It
// belongs to the fixed steps like walking does, and it changes nothing itself: it writes down which cells should change.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "engine/change/changes.hpp"
#include "engine/hands/hand_table.hpp"
#include "engine/physics/ray.hpp"
#include "engine/physics/walker.hpp"

namespace engine {

inline constexpr std::size_t kRow = 9;

struct Reach {
    double far = 5;             // metres from the eyes
    float strike = 0.25F;       // seconds until a cell is gone, the same for all kinds
    float place_again = 0.25F;  // seconds between one and the next while the button is held
};

struct Hands {
    std::array<CellId, kRow> row = empty_row();  // kUnknown: nothing there
    std::size_t slot = 0;

    // From here on it is what one step leaves for the next.
    std::optional<Seen> seen;  // what is looked at, for whoever draws a frame round it
    float struck = 0;          // 0..1: how nearly the cell looked at is gone
    Int3 striking;
    float wait = 0;                     // seconds until the next one is put down
    bool used = false, picked = false;  // the button was down in the last step

    static constexpr std::array<CellId, kRow> empty_row() {
        std::array<CellId, kRow> row{};
        row.fill(kUnknown);
        return row;
    }
};

// All that the next step depends on, as plain numbers: whoever repeats a game compares them. `seen` is left out, since every
// step looks anew.
using HandNumbers = std::array<std::uint32_t, kRow + 7>;
HandNumbers numbers_of(const Hands& hands);

// The box round the thing that is looked at, for whoever draws a frame round it: a pole gets a thin one.
struct Outline {
    Place low, high;
};
Outline outline_of(const SolidTable& solids, const Seen& seen);

// One step. `deed` becomes what is to change, or empty. It asks only for what the hand itself does; see CellRules for the rest.
// `others` are the bodies besides the walker's own in which nothing may be built.
void step_hands(Ground& ground, const HandTable& table, Hands& hands, const Walker& walker, std::span<const Body> others, const Wishes& wishes, const Reach& reach,
                float seconds, Deed& deed);

}  // namespace engine
