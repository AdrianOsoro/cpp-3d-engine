// Which key, button or trigger does what. The game knows only Actions; the player decides here how they are given. An input is
// written as a word for the device and SDL's name of the part: "key Space", "mouse left", "pad a". A key is meant by its place
// on the keyboard, so W A S D stay together on every keyboard. Plain data: no window and no SDL is needed.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/platform/action_table.hpp"

namespace engine {

class Bindings {
public:
    // The usual ones of a game with these actions. An input that the game wants for itself is taken from the engine's own controls.
    explicit Bindings(const ActionTable& game = {});
    Bindings usual() const { return Bindings(game_); }

    // All that there is: the engine's own controls, then the game's actions. The rest throws std::out_of_range for any other.
    std::size_t controls() const { return inputs_.size(); }
    std::string_view name_of(Control control) const { return row_of(control).name; }    // for a file: "jump"
    std::string_view label_of(Control control) const { return row_of(control).label; }  // for the player: "Jump"
    std::optional<Control> control_named(std::string_view name) const;
    const std::vector<std::string>& of(Control control) const { return inputs_.at(index_of(control)); }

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
        std::array<bool, kMostControls> read_{};
    };
    friend bool operator==(const Bindings& a, const Bindings& b) { return a.inputs_ == b.inputs_; }

private:
    const ActionRow& row_of(Control control) const;
    void take_away(std::string_view input);

    ActionTable game_;
    std::vector<std::vector<std::string>> inputs_;  // by Control
};

}  // namespace engine
