// What hands can do with each number in a cell. The game fills this in: the engine knows no doors, only that a click on this
// number makes that number of it. All of it is plain data, so the same wishes change the world in the same way everywhere. What
// follows from a change, such as the other half of an opened door, is the business of the CellRules (engine/change).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/voxel/looks.hpp"

namespace engine {

constexpr Int3 step_of(Side side) {
    const int by = is_positive(side) ? 1 : -1;
    return {axis_of(side) == 0 ? by : 0, axis_of(side) == 1 ? by : 0, axis_of(side) == 2 ? by : 0};
}
// Quarters of a turn, as people look: north, east, south, west.
inline constexpr std::array kQuarters{Side::north, Side::east, Side::south, Side::west};

// How something is put down: the side that was clicked on, where the player looks, and whether it was the upper half of a side.
struct Placing {
    Side side = Side::up;
    std::size_t quarter = 0;
    bool upper = false;
};
inline constexpr std::size_t kPlacings = 6 * 4 * 2;
constexpr std::size_t index_of(const Placing& placing) { return (index_of(placing.side) * 4 + placing.quarter) * 2 + (placing.upper ? 1 : 0); }

struct HandKind {
    static constexpr std::uint32_t kNone = 0xffffffff;

    bool stays = false;      // nobody can take it away
    bool gives_way = false;  // what is put there takes its place: air, grass, water
    CellId held = kUnknown;  // the form in which it is kept in the row. kUnknown: it cannot be picked
    CellId used = kUnknown;  // what a click makes of it, such as an open door. kUnknown: nothing
    // Something larger than a cell: where its other half is put down, and what that is. (0, 0, 0) means that there is none.
    Int3 other = {};
    CellId other_id = kUnknown;
    // The side on which it needs something solid to be put down: a flower stands on the ground, a ladder leans on a wall.
    bool rests = false;
    Side rests_on = Side::down;
    // What it becomes when one more of its kind (the same `held`) is put to it, such as a full cell out of two halves. kUnknown:
    // nothing. Clicked on its open side, it takes the next one in itself.
    CellId doubled = kUnknown;
    Side open_side = Side::up;
    // A door hangs on one side: the same door on the other side, whether this one hangs on the right, and which way it looks as a
    // place in kQuarters. kUnknown: it does not hang.
    CellId rehung = kUnknown;
    bool hangs_right = false;
    std::uint8_t quarter = 0;
    std::uint32_t forms = kNone;  // in HandTable::forms; without one it is always put down as it is held
};

struct HandTable {
    std::vector<HandKind> kinds;                       // by the number in a cell
    std::vector<std::array<CellId, kPlacings>> forms;  // by index_of(Placing); kUnknown where it cannot be put so

    // Numbers that the table does not know, and land that is not loaded, can be neither taken nor replaced.
    const HandKind& kind(CellId id) const {
        static constexpr HandKind kUntouchable{.stays = true};
        return id < kinds.size() ? kinds[id] : kUntouchable;
    }
    // Throws std::invalid_argument if it names a number or a list that is not there.
    void check() const;
};

// For a game without rules of its own: everything can be taken and put down as it is.
HandTable plain_hands(std::size_t names);

}  // namespace engine
