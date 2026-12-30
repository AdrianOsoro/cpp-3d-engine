// What a player can do in the game about the city, the keys for it, and the hints that teach them. The engine knows none of these.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "engine/menu/hud.hpp"
#include "engine/platform/action_table.hpp"

namespace tools {

enum class Action : std::uint8_t { jump, crouch, sprint, use, attack, fly, pick, borders, count };

inline constexpr std::array kKeyRows{
    engine::row(Action::jump, "jump", "Jump", {"key Space", "pad a"}),
    engine::row(Action::crouch, "crouch", "Crouch", {"key Left Ctrl", "key C", "pad b"}),
    engine::row(Action::sprint, "sprint", "Run", {"key Left Shift", "key Right Shift", "pad leftstick"}),
    engine::row(Action::use, "use", "Use, put down", {"mouse right", "key E", "pad x", "pad lefttrigger"}),
    engine::row(Action::attack, "attack", "Take away", {"mouse left", "pad righttrigger"}),
    engine::row(Action::fly, "fly", "Fly", {"key F", "pad y"}),
    engine::row(Action::pick, "pick", "Take same kind", {"mouse middle", "pad rightstick"}),
    engine::row(Action::borders, "borders", "Land borders", {"key F6"}),
};
inline constexpr engine::ActionTable kKeys(kKeyRows, Action::count);

// `label`: the key of a control in the player's words.
inline std::vector<engine::Hint> usual_hints(const std::function<std::string(engine::Control)>& label) {
    using engine::Control;
    using Of = engine::Hint::Of;
    const auto hint = [&](auto action, std::string name, std::string does) {
        return engine::Hint{Of::control, engine::control_of(action), std::move(name), label(engine::control_of(action)), std::move(does)};
    };
    const std::string going = label(Control::forward) + " " + label(Control::left) + " " + label(Control::back) + " " + label(Control::right);
    return {
        {Of::turning, {}, "look", "Mouse", "look round"},
        {Of::going, {}, "walk", going, "walk"},
        hint(Action::jump, "jump", "jump; fly up"),
        hint(Action::sprint, "run", "run"),
        hint(Action::crouch, "crouch", "crouch; fly down"),
        hint(Action::attack, "take", "take away"),
        hint(Action::use, "put", "put down; open a door"),
        {Of::choosing, {}, "choose", "Wheel, 1 to 9", "choose what to put down"},
        hint(Action::pick, "pick", "take the same kind in hand"),
        hint(Action::fly, "fly", "fly, and walk again"),
        hint(Control::menu, "menu", "menu"),
    };
}

}  // namespace tools
