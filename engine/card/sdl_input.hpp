// What SdlWindow remembers of keyboard, mouse and gamepad, and how their keys and buttons are numbered. Only for sdl_window.cpp and sdl_input.cpp.
#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

#include "engine/card/sdl_window.hpp"

namespace engine {

// Every input has a number: first the keys, then the mouse's buttons, the gamepad's, and its two triggers, which count as buttons.
inline constexpr std::size_t kMouse = SDL_SCANCODE_COUNT, kMouseButtons = 6;  // SDL counts them from 1
inline constexpr std::size_t kPad = kMouse + kMouseButtons, kTriggers = kPad + SDL_GAMEPAD_BUTTON_COUNT, kInputs = kTriggers + 2;

// What is down is counted, not just noted: Ctrl and C both crouch, and letting go of one must not end it. It is kept from
// events alone, so that nothing is lost between two frames and tests can play a keyboard.
struct SdlWindow::Events {
    std::array<bool, kInputs> down{};
    std::array<std::optional<Control>, kInputs> does{};
    float wheel = 0;  // what is left of a notch: fine wheels turn by parts of one
    bool stick_over = false;  // it counts in a menu once each time it is pushed

    void let_all_go() {
        down = {};
        wheel = 0;
        stick_over = false;
    }
    void let_pad_go() { std::fill(down.begin() + kPad, down.end(), false); }
    // A key that does nothing else may still do what it always did.
    bool free_key(SDL_Scancode code) const { return down[code] && !does[code]; }
};

}  // namespace engine
