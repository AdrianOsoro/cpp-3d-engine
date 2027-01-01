// The window and its keys, mouse and gamepad, as the engine sees them: SdlWindow (engine/card) is one. See screen.hpp.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "engine/platform/actions.hpp"
#include "engine/platform/bindings.hpp"
#include "engine/platform/stick.hpp"

namespace engine {

struct LookRules {
    float mouse = 0.0022F;  // radians for each step of the mouse
    float stick = 2.6F;     // radians a second with the stick pushed right over; arrow keys turn as fast
    bool mouse_turned = false;  // pushing the mouse away looks down
    StickRules stick_goes{};
    StickRules stick_turns{.curve = 1.6F};
};

class Window {
public:
    virtual ~Window() = default;
    // In true pixels, which on a sharp screen are smaller than the units its programs count in. Changes when the player
    // pulls at the window's edge.
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual bool visible() const = 0;  // false while it is minimised or fully covered: nothing needs to be drawn then
    // What the player did since the last call, `seconds` ago. While nothing is visible it waits a moment for something to
    // happen, so that a hidden game costs next to nothing.
    virtual Actions read_actions(double seconds) = 0;
    // From now on these keys do what they say; what is down is let go. Returns the inputs that this window does not know.
    virtual std::vector<std::string> use_bindings(const Bindings& bindings) = 0;
    // An input as the player reads it on the thing itself, on this keyboard.
    virtual std::string label_of(std::string_view input) const = 0;
    virtual void look_by(const LookRules& look) = 0;  // how far the head turns for the mouse and the stick
    // A held mouse is hidden, stays inside and turns the head. Without it the player can click elsewhere.
    virtual void hold_mouse(bool hold) = 0;
    virtual bool holds_mouse() const = 0;
    virtual void take_text(bool take) = 0;  // whether typed letters are wanted, see MenuInput::typed
    virtual void fill_screen(bool fill) = 0;
    virtual bool fills_screen() const = 0;
    // Pictures follow the screen's beat (vsync), as at the start, or each is shown at once: the quickest answer to a key, but it may
    // show parts of two pictures. False if this screen cannot do that; then all stays as it was.
    virtual bool follow_beat(bool follow) = 0;
    virtual double beat() const = 0;  // seconds from one picture of the screen to the next, 0 if unknown
    virtual void show() = 0;  // puts the last picture on the screen, and waits for its beat if it follows that
};

}  // namespace engine
