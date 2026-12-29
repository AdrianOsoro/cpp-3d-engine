// What the player wants, in the game's own words. Which key, button or stick means it is decided by the window alone, so
// walking and tests know nothing of keyboards.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace engine {

enum class Action : std::uint8_t { jump, crouch, sprint, use, attack, fly, menu, full_screen, numbers, fewer_pixels, pick };
inline constexpr std::size_t kActions = 11;

struct Actions {
    float forward = 0, right = 0;          // -1..1: where to go. Together never longer than 1, so slanting is not faster
    float turn_right = 0, turn_up = 0;     // radians since the last frame: add them to where the player looks
    std::array<bool, kActions> held{};     // down now
    std::array<bool, kActions> pressed{};  // went down since the last frame, even if it is up again already
    int slot = -1;                         // the number key that went down since the last frame, from 0; -1 if none did
    int scroll = 0;                        // so many further along a row since the last frame; less than 0 is back
    bool wants_to_close = false;           // the window's cross was clicked, or the computer is shutting down

    bool is_held(Action action) const { return held[static_cast<std::size_t>(action)]; }
    bool was_pressed(Action action) const { return pressed[static_cast<std::size_t>(action)]; }
};

}  // namespace engine
