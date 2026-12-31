// How a game names its own actions. It has an enum of its own and one table, and each row of the table says which action it
// belongs to, so an action that is added, forgotten or moved cannot shift the others. All of it is checked when compiling:
//
//   enum class Act : std::uint8_t { jump, brake, count };
//   constexpr std::array kRows{
//       engine::row(Act::jump, "jump", "Jump", {"key Space", "pad a"}),
//       engine::row(Act::brake, "brake", "Brake", {"key B"}),
//   };
//   constexpr engine::ActionTable kKeys(kRows, Act::count);
//
// The game then asks for actions.is_held(Act::jump). The engine needs only the table: see Bindings.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>

#include "engine/platform/actions.hpp"

namespace engine {

struct ActionRow {
    std::size_t action = 0;            // its number in the game's enum
    std::string_view name, label;      // for the settings file: "full_screen". For the player: "Full screen"
    std::array<std::string_view, 4> usual{};  // keys and buttons at the start, as bindings.hpp writes them
    bool free = false;                 // it is meant to have none
};

inline constexpr bool may_be_free = true;
template <GameAction Act>
constexpr ActionRow row(Act action, std::string_view name, std::string_view label, std::array<std::string_view, 4> usual, bool free = false) {
    return {static_cast<std::size_t>(action), name, label, usual, free};
}

// "key Space", "mouse left", "pad a": a device and one of its parts.
constexpr std::string_view device_of(std::string_view input) { return input.substr(0, input.find(' ')); }
constexpr bool makes_sense(std::string_view input) {
    const std::string_view device = device_of(input);
    return (device == "key" || device == "mouse" || device == "pad") && input.size() > device.size() + 1;
}

inline constexpr std::string_view kAlwaysMenu = "key Escape";  // nobody can lock themselves out of the menu

constexpr ActionRow own_row(Control control, std::string_view name, std::string_view label, std::array<std::string_view, 4> usual) {
    return {index_of(control), name, label, usual, false};
}
// The controls that every game has.
inline constexpr std::array kOwnRows{
    own_row(Control::forward, "forward", "Forward", {"key W"}),
    own_row(Control::back, "back", "Back", {"key S"}),
    own_row(Control::left, "left", "Left", {"key A"}),
    own_row(Control::right, "right", "Right", {"key D"}),
    own_row(Control::menu, "menu", "Menu", {kAlwaysMenu, "pad start"}),
    own_row(Control::full_screen, "full_screen", "Full screen", {"key F11"}),
    own_row(Control::numbers, "numbers", "Numbers", {"key F3", "pad back"}),
    own_row(Control::fewer_pixels, "fewer_pixels", "Sharpness", {"key F4"}),
    own_row(Control::trace, "trace", "Write a trace", {"key F8"}),
    own_row(Control::next, "next", "Next item", {"pad rightshoulder"}),
    own_row(Control::previous, "previous", "Previous item", {"pad leftshoulder"}),
};

// What is wrong with some rows, or nothing. `own`: rows that others have already.
constexpr std::string_view problem_in(std::span<const ActionRow> rows, std::size_t count, std::span<const ActionRow> own = kOwnRows) {
    if (rows.size() != count) {
        return "there is not one row for each action";
    }
    if (count > kMostControls - own.size()) {
        return "there are too many actions";
    }
    const auto used = [](const ActionRow& row, std::string_view input) { return std::ranges::contains(row.usual, input); };
    for (std::size_t i = 0; i < count; ++i) {
        const ActionRow& row = rows[i];
        if (row.action != i) {
            return "the rows are not in the order of the actions";
        }
        if (row.name.empty() || row.label.empty()) {
            return "an action has no name or no label";
        }
        if (!std::ranges::all_of(row.name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; })) {
            return "a name may have only a to z, 0 to 9 and _";
        }
        if (row.usual[0].empty() != row.free) {
            return "an action has no usual key, or has one and is said to be free";
        }
        if (std::ranges::any_of(own, [&](const ActionRow& other) { return other.name == row.name || other.label == row.label; })) {
            return "a name or a label belongs to the engine";
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (rows[j].name == row.name || rows[j].label == row.label) {
                return "a name or a label is there twice";
            }
        }
        for (std::size_t k = 0; k < row.usual.size(); ++k) {
            const std::string_view input = row.usual[k];
            if (input.empty()) {
                continue;
            }
            if (!makes_sense(input) || (input == kAlwaysMenu && !own.empty())) {
                return "a usual key is no key, or is the one that always leads to the menu";
            }
            if (std::find(row.usual.begin(), row.usual.begin() + k, input) != row.usual.begin() + k || std::ranges::any_of(rows.first(i), [&](const ActionRow& other) { return used(other, input); })) {
                return "a usual key is there twice";
            }
        }
    }
    return {};
}

static_assert(problem_in(kOwnRows, kOwnControls, {}).empty(), "each of the engine's own controls needs one whole row, in their order");

// A table that has been checked. There is no way to get one that is wrong: the compiler stops at the `throw` and shows its words.
class ActionTable {
public:
    constexpr ActionTable() = default;  // a game without actions of its own
    // The rows must stay: make them constexpr, outside of functions.
    template <std::size_t N, GameAction Act>
    consteval ActionTable(const std::array<ActionRow, N>& rows, Act count) : rows_(rows) {
        if (const std::string_view problem = problem_in(rows, static_cast<std::size_t>(count)); !problem.empty()) {
            throw problem;  // NOLINT(bugprone-std-exception-baseclass): never thrown, it stops the compiler
        }
    }
    constexpr std::span<const ActionRow> rows() const { return rows_; }

private:
    std::span<const ActionRow> rows_;
};

}  // namespace engine
