// How Minecraft's blocks behave under a player's hands: which way a stair is put down, what a click makes of a door, how fences
// reach out to each other. Everything is worked out from the names, once for the whole list, so that play itself reads no text.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/change/changes.hpp"
#include "engine/hands/hand_table.hpp"

namespace replica {

// All names that this one can become by being put down, clicked or joined to its neighbours, itself among them, in a fixed order.
std::vector<std::string> forms_of(const std::string& name);
// These names, and behind them all others that they can become, each once.
std::vector<std::string> forms_of(std::span<const std::string> names);

// Names that are not in the list are left out of the rules: with may_become() all of them are there.
engine::HandTable hands_of(std::span<const std::string> names);

// What lies in the row when a new world begins: nine names, in the forms in which they are held.
std::span<const std::string> first_row();

// The block whose colour creatures have, as long as they are only boxes.
std::string_view creature_look();

// "minecraft:oak_stairs[facing=north]" is "Oak stairs" to people.
std::string label_of(std::string_view name);

// The side on which a block needs something to stand on or to hang from; nothing if it stays where it is.
std::optional<engine::Side> rests_on(std::string_view name);

// The arms of fences, panes and walls and the corners of stairs, by the rules of connect_blocks() in src/core.
class Joins {
public:
    explicit Joins(std::span<const std::string> names);

    // What has to be joined anew when this cell has changed: the cell itself and its neighbours. at(cell) is what is there now.
    void join(engine::Int3 changed, const std::function<engine::CellId(engine::Int3)>& at, std::vector<engine::Change>& more) const;

private:
    enum class Kind : std::uint8_t { other, sturdy, stairs, fence, gate, wall, pane };
    struct Info {
        Kind kind = Kind::other;
        bool wooden = false, top = false;
        std::uint8_t facing = 0;     // a quarter: north, east, south, west
        std::uint32_t family = 0;    // where its forms begin in `forms_`
    };
    engine::CellId joined(engine::Int3 cell, const std::function<engine::CellId(engine::Int3)>& at) const;

    std::vector<Info> infos_;
    std::vector<engine::CellId> forms_;  // 16 for a fence or a pane, 64 for a wall, 5 for a stair
};

}  // namespace replica
