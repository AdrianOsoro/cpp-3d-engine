// What the player wants, in the game's own words. Which key, button or stick means it is decided by the window alone, so
// walking and tests know nothing of keyboards.
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>

namespace engine {

// Everything a key can stand for. These here belong to every game; what a game adds follows after them, see action_table.hpp.
enum class Control : std::uint8_t { forward, back, left, right, menu, full_screen, numbers, fewer_pixels, trace, next, previous, first_of_game };
inline constexpr std::size_t kOwnControls = static_cast<std::size_t>(Control::first_of_game);
inline constexpr std::size_t kMostControls = 64;  // the room for all of them; a table with more is refused
constexpr std::size_t index_of(Control control) { return static_cast<std::size_t>(control); }

// The actions of a game: an enum of its own, counted from 0.
template <typename Act>
concept GameAction = std::is_enum_v<Act> && !std::same_as<Act, Control>;
constexpr Control control_of(Control control) { return control; }
constexpr Control control_of(GameAction auto action) { return static_cast<Control>(kOwnControls + static_cast<std::size_t>(action)); }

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
    std::array<bool, kMostControls> held{};     // down now, by Control
    std::array<bool, kMostControls> pressed{};  // went down since the last frame, even if it is up again already
    int slot = -1;                         // the number key that went down since the last frame, from 0; -1 if none did
    int scroll = 0;                        // so many further along a row since the last frame; less than 0 is back
    bool wants_to_close = false;           // the window's cross was clicked, or the computer is shutting down
    MenuInput menu;

    // Each takes a Control or an action of the game.
    bool is_held(auto action) const { return held[index_of(control_of(action))]; }
    bool was_pressed(auto action) const { return pressed[index_of(control_of(action))]; }
    // For whoever plays in the player's place, such as a test.
    void hold(auto action) { held[index_of(control_of(action))] = true; }
    void press(auto action) { held[index_of(control_of(action))] = pressed[index_of(control_of(action))] = true; }
};

// What was pressed in a menu must not go on in the game: the click on "Back to the game" is no blow, and the button that chose
// it is no jump. After forget_held() an action counts only once its key has been let go.
class FreshPresses {
public:
    void forget_held() { old_.fill(true); }
    void step(Actions& actions) {
        for (std::size_t i = 0; i < kMostControls; ++i) {
            old_[i] = old_[i] && actions.held[i];
            actions.held[i] = actions.held[i] && !old_[i];
            actions.pressed[i] = actions.pressed[i] && !old_[i];
        }
    }

private:
    std::array<bool, kMostControls> old_{};
};

}  // namespace engine
