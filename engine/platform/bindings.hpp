// Which key, button or trigger does what. The game knows only Actions; the player decides here how they are given. An input is
// written as a word for the device and SDL's name of the part: "key Space", "mouse left", "pad a". A key is meant by its place
// on the keyboard, so W A S D stay together on every keyboard. Plain data: no window and no SDL is needed.
#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/platform/actions.hpp"

namespace engine {

// Everything a key can stand for: going, all Actions in their order, and choosing from the row.
enum class Control : std::uint8_t { forward, back, left, right, first_action, next = first_action + kActions, previous };
inline constexpr std::size_t kControls = static_cast<std::size_t>(Control::previous) + 1;
constexpr Control control_of(Action action) { return static_cast<Control>(static_cast<std::size_t>(Control::first_action) + static_cast<std::size_t>(action)); }
constexpr std::optional<Action> action_of(Control control) {
    const auto place = static_cast<std::size_t>(control), first = static_cast<std::size_t>(Control::first_action);
    return place >= first && place < first + kActions ? std::optional(static_cast<Action>(place - first)) : std::nullopt;
}
// For lists that go by position, one entry for each Control: a list that is too short ends with empty ones. Checked when compiling.
template <std::size_t N>
consteval bool all_named(const std::array<std::string_view, N>& names) {
    for (std::size_t i = 0; i < N; ++i) {
        if (names[i].empty() || std::find(names.begin(), names.begin() + i, names[i]) != names.begin() + i) {
            return false;
        }
    }
    return true;
}
std::string_view name_of(Control control);  // for a file: "jump"
std::optional<Control> control_named(std::string_view name);

class Bindings {
public:
    static constexpr std::string_view kAlwaysMenu = "key Escape";  // nobody can lock themselves out of the menu

    Bindings();  // the usual ones
    const std::vector<std::string>& of(Control control) const { return inputs_[static_cast<std::size_t>(control)]; }
    // The player pressed `input` for `control`. It takes the place of what this control had on the same device: keyboard, mouse or
    // gamepad. A control that had it before gets the old one instead. False, and nothing changes, for the key that is always the menu.
    bool bind(Control control, std::string_view input);

    // As lines "control jump = key Space", only of controls that are not as usual; without any input it is "control jump =".
    std::string to_text() const;
    // Reads one such line, without the word control. One control has one line for each input, and the first takes away the usual ones.
    class Reader {
    public:
        explicit Reader(Bindings& to) : to_(to) {}
        void line(std::string_view control, std::string_view input);  // what makes no sense is passed over

    private:
        Bindings& to_;
        std::array<bool, kControls> read_{};
    };
    friend bool operator==(const Bindings&, const Bindings&) = default;

private:
    void take_away(std::string_view input);
    std::array<std::vector<std::string>, kControls> inputs_;
};

}  // namespace engine
