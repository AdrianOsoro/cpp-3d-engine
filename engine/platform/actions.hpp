// What the player wants, in the game's own words. Which key, button or stick means it is decided by the window alone, so
// walking and tests know nothing of keyboards.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace engine {

enum class Action : std::uint8_t { jump, crouch, sprint, use, attack, fly, menu, full_screen, numbers, fewer_pixels, pick, borders, trace, count };
inline constexpr std::size_t kActions = static_cast<std::size_t>(Action::count);  // never a number: two branches that add one would each count wrong

// The same keys and buttons once more, as a menu understands them. Held keys repeat themselves, as in every program.
struct MenuInput {
    bool up = false, down = false, left = false, right = false, choose = false, back = false, erase = false;
    std::string typed = {};            // UTF-8, only after Window::take_text(true)
    int pointer_x = 0, pointer_y = 0;  // pixels of the window
    bool pointer_moved = false, clicked = false;
    int scroll = 0;  // notches of the wheel, down is positive
    std::string pressed = {};  // the key or button that went down last, as bindings.hpp writes it: for "press a key"
};

struct Actions {
    float forward = 0, right = 0;          // -1..1: where to go. Together never longer than 1, so slanting is not faster
    float turn_right = 0, turn_up = 0;     // radians since the last frame: add them to where the player looks
    std::array<bool, kActions> held{};     // down now
    std::array<bool, kActions> pressed{};  // went down since the last frame, even if it is up again already
    int slot = -1;                         // the number key that went down since the last frame, from 0; -1 if none did
    int scroll = 0;                        // so many further along a row since the last frame; less than 0 is back
    bool wants_to_close = false;           // the window's cross was clicked, or the computer is shutting down
    MenuInput menu;

    bool is_held(Action action) const { return held[static_cast<std::size_t>(action)]; }
    bool was_pressed(Action action) const { return pressed[static_cast<std::size_t>(action)]; }
};

// What was pressed in a menu must not go on in the game: the click on "Back to the game" is no blow, and the button that chose
// it is no jump. After forget_held() an action counts only once its key has been let go.
class FreshPresses {
public:
    void forget_held() { old_.fill(true); }
    void step(Actions& actions) {
        for (std::size_t i = 0; i < kActions; ++i) {
            old_[i] = old_[i] && actions.held[i];
            actions.held[i] = actions.held[i] && !old_[i];
            actions.pressed[i] = actions.pressed[i] && !old_[i];
        }
    }

private:
    std::array<bool, kActions> old_{};
};

}  // namespace engine
