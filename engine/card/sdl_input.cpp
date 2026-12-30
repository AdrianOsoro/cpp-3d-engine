// Keyboard, mouse and gamepad: what each key is called and does, and what the player wants in this frame.
#include "engine/card/sdl_input.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

#include "engine/card/overlay.hpp"

namespace engine {

namespace {

constexpr Sint32 kHiddenWait = 100;       // milliseconds
constexpr float kTriggerPulled = 0.4F;

constexpr std::array<std::string_view, kMouseButtons> kMouseNames{"", "left", "middle", "right", "4", "5"};
constexpr std::array<std::string_view, 2> kTriggerNames{"lefttrigger", "righttrigger"};

std::string input_name(std::size_t input) {
    const auto named = [](std::string_view device, std::string_view name) { return name.empty() ? std::string() : std::string(device) + std::string(name); };
    if (input < kMouse) {
        return named("key ", SDL_GetScancodeName(static_cast<SDL_Scancode>(input)));
    }
    if (input < kPad) {
        return named("mouse ", kMouseNames[input - kMouse]);
    }
    if (input < kTriggers) {
        const char* const name = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(input - kPad));
        return named("pad ", name == nullptr ? "" : name);
    }
    return named("pad ", kTriggerNames[input - kTriggers]);
}

std::optional<std::size_t> input_named(std::string_view name) {
    for (std::size_t i = 0; i < kInputs; ++i) {
        if (!name.empty() && input_name(i) == name) {
            return i;
        }
    }
    return std::nullopt;
}

void note(MenuInput& menu, const SDL_KeyboardEvent& key) {
    switch (key.scancode) {
        case SDL_SCANCODE_UP: menu.up = true; break;
        case SDL_SCANCODE_DOWN:
        case SDL_SCANCODE_TAB: menu.down = true; break;
        case SDL_SCANCODE_LEFT: menu.left = true; break;
        case SDL_SCANCODE_RIGHT: menu.right = true; break;
        case SDL_SCANCODE_BACKSPACE: menu.erase = true; break;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER: menu.choose = menu.choose || (!key.repeat && (key.mod & SDL_KMOD_ALT) == 0); break;
        case SDL_SCANCODE_ESCAPE: menu.back = menu.back || !key.repeat; break;
        default: break;
    }
}

void note(MenuInput& menu, SDL_GamepadButton button) {
    switch (button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: menu.up = true; break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: menu.down = true; break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: menu.left = true; break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: menu.right = true; break;
        case SDL_GAMEPAD_BUTTON_SOUTH: menu.choose = true; break;
        case SDL_GAMEPAD_BUTTON_EAST:
        case SDL_GAMEPAD_BUTTON_START: menu.back = true; break;
        default: break;
    }
}

Stick stick(SDL_Gamepad* pad, SDL_GamepadAxis x_axis, SDL_GamepadAxis y_axis, const StickRules& rules) {
    if (pad == nullptr) {
        return {};
    }
    constexpr float kMost = SDL_JOYSTICK_AXIS_MAX;
    return stick(static_cast<float>(SDL_GetGamepadAxis(pad, x_axis)) / kMost, static_cast<float>(SDL_GetGamepadAxis(pad, y_axis)) / kMost, rules);
}

}  // namespace

std::vector<std::string> SdlWindow::use_bindings(const Bindings& bindings) {
    std::vector<std::string> unknown;
    events_->let_all_go();
    events_->does = {};
    for (std::size_t i = 0; i < bindings.controls(); ++i) {
        for (const std::string& name : bindings.of(static_cast<Control>(i))) {
            bool known = false;
            for (std::size_t input = 0; input < kInputs; ++input) {  // SDL calls two keys Return: both do it
                if (input_name(input) == name) {
                    events_->does[input] = static_cast<Control>(i);
                    known = true;
                }
            }
            if (!known) {
                unknown.push_back(name);
            }
        }
    }
    events_->does[SDL_SCANCODE_ESCAPE] = Control::menu;
    return unknown;
}

std::string SdlWindow::label_of(std::string_view name) const {
    const std::optional<std::size_t> input = input_named(name);
    if (!input) {
        return std::string(name);
    }
    if (*input < kMouse) {  // W A S D are Z Q S D on a French keyboard, and that is what is printed on them
        const char* const printed = SDL_GetKeyName(SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(*input), SDL_KMOD_NONE, false));
        return printed == nullptr || *printed == 0 ? std::string(name.substr(4)) : printed;
    }
    if (*input < kPad) {
        constexpr std::array<const char*, kMouseButtons> kPrinted{"", "Left button", "Middle button", "Right button", "Mouse 4", "Mouse 5"};
        return kPrinted[*input - kMouse];
    }
    if (*input < kTriggers) {
        switch (SDL_GetGamepadButtonLabel(gamepad_, static_cast<SDL_GamepadButton>(*input - kPad))) {
            case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
            case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
            case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
            case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
            case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "cross";
            case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "circle";
            case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "square";
            case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "triangle";
            default: break;
        }
    }
    constexpr std::array<std::pair<std::string_view, const char*>, 14> kPrinted{{{"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"}, {"back", "Back"}, {"start", "Start"}, {"guide", "Guide"},
        {"leftstick", "Left stick"}, {"rightstick", "Right stick"}, {"leftshoulder", "Left shoulder"}, {"rightshoulder", "Right shoulder"}, {"lefttrigger", "Left trigger"},
        {"righttrigger", "Right trigger"}, {"misc1", "Share"}}};
    const auto found = std::ranges::find(kPrinted, name.substr(4), &std::pair<std::string_view, const char*>::first);
    return found == kPrinted.end() ? std::string(name.substr(4)) : found->second;
}

void SdlWindow::open_gamepad(unsigned id) {
    if (gamepad_ == nullptr) {
        gamepad_ = SDL_OpenGamepad(id);
    }
}

Actions SdlWindow::read_actions(double seconds) {
    Actions out;
    if (!visible()) {
        SDL_WaitEventTimeout(nullptr, kHiddenWait);  // the event stays in the queue
    }
    for (SDL_Event event; SDL_PollEvent(&event);) {
        if (overlay_ != nullptr && overlay_->takes(event)) {
            continue;
        }
        take_event(event, out);
    }
    read_triggers(out);
    read_held(seconds, out);
    return out;
}

void SdlWindow::take_event(const SDL_Event& event, Actions& out) {
    Events& e = *events_;
    switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: out.wants_to_close = true; break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: e.let_all_go(); break;  // keys let go elsewhere are never told to us
        case SDL_EVENT_KEY_DOWN: press_key(event.key, out); break;
        case SDL_EVENT_KEY_UP:
            if (event.key.scancode < SDL_SCANCODE_COUNT) {
                put(event.key.scancode, false, out);
            }
            break;
        case SDL_EVENT_TEXT_INPUT: out.menu.typed += event.text.text; break;
        case SDL_EVENT_MOUSE_MOTION:
            if (!holds_mouse()) {
                point(event.motion.x, event.motion.y, out);
                out.menu.pointer_moved = true;
            } else {
                out.turn_right += event.motion.xrel * look_.mouse;
                out.turn_up -= event.motion.yrel * look_.mouse * (look_.mouse_turned ? -1.0F : 1.0F);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.down && event.button.button == SDL_BUTTON_LEFT && !holds_mouse()) {
                point(event.button.x, event.button.y, out);
                out.menu.clicked = true;
            }
            if (event.button.button > 0 && event.button.button < kMouseButtons) {
                put(kMouse + event.button.button, event.button.down, out);
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL: {
            e.wheel -= event.wheel.y;  // towards the player is further along the row
            const float notches = std::trunc(e.wheel);
            out.scroll += static_cast<int>(notches);
            out.menu.scroll += static_cast<int>(notches);
            e.wheel -= notches;
            break;
        }
        case SDL_EVENT_GAMEPAD_ADDED: open_gamepad(event.gdevice.which); break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (gamepad_ != nullptr && SDL_GetGamepadID(gamepad_) == event.gdevice.which) {
                SDL_CloseGamepad(gamepad_);
                gamepad_ = nullptr;
                e.let_pad_go();
                int many = 0;  // another one may be there already, of which we were told long ago
                SDL_JoystickID* const others = SDL_GetGamepads(&many);
                for (int i = 0; i < many; ++i) {
                    if (others[i] != event.gdevice.which) {
                        open_gamepad(others[i]);
                    }
                }
                SDL_free(others);
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (event.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) {
                if (event.gbutton.down) {
                    note(out.menu, static_cast<SDL_GamepadButton>(event.gbutton.button));
                }
                put(kPad + event.gbutton.button, event.gbutton.down, out);
            }
            break;
        default: break;
    }
}

// Notes that an input is down or up now. What it does counts as pressed only when it was not down before.
void SdlWindow::put(std::size_t input, bool down, Actions& out) {
    Events& e = *events_;
    const bool fresh = down && !e.down[input];
    e.down[input] = down;
    if (!fresh) {
        return;
    }
    if (std::string name = input_name(input); !name.empty()) {
        out.menu.pressed = std::move(name);
    }
    if (const std::optional<Control> control = e.does[input]) {
        out.pressed[index_of(*control)] = true;
        out.scroll += *control == Control::next ? 1 : *control == Control::previous ? -1 : 0;
    }
}

void SdlWindow::point(float x, float y, Actions& out) const {  // the mouse counts in the desktop's units
    const float sharp = SDL_GetWindowPixelDensity(window_);
    out.menu.pointer_x = static_cast<int>(x * sharp);
    out.menu.pointer_y = static_cast<int>(y * sharp);
}

void SdlWindow::press_key(const SDL_KeyboardEvent& key, Actions& out) {
    note(out.menu, key);
    if (!key.repeat && key.scancode < SDL_SCANCODE_COUNT) {
        const SDL_Scancode code = key.scancode;
        if (code == SDL_SCANCODE_RETURN && (key.mod & SDL_KMOD_ALT) != 0) {
            out.pressed[index_of(Control::full_screen)] = true;  // as in every program
            return;
        }
        put(code, true, out);
        if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9 && events_->free_key(code)) {
            out.slot = code - SDL_SCANCODE_1;
        }
    }
}

void SdlWindow::read_triggers(Actions& out) {
    if (gamepad_ != nullptr) {
        for (const auto& [input, axis] : {std::pair{kTriggers, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}, {kTriggers + 1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}}) {
            put(input, static_cast<float>(SDL_GetGamepadAxis(gamepad_, axis)) > kTriggerPulled * SDL_JOYSTICK_AXIS_MAX, out);
        }
    }
}

// What is held down, and how far the sticks are pushed: where to go and how fast to turn.
void SdlWindow::read_held(double seconds, Actions& out) {
    Events& e = *events_;
    std::array<bool, kMostControls>& on = out.held;
    for (std::size_t i = 0; i < kInputs; ++i) {
        if (e.down[i] && e.does[i]) {
            on[index_of(*e.does[i])] = true;
        }
    }
    const auto both = [](bool more, bool less) { return (more ? 1.0F : 0.0F) - (less ? 1.0F : 0.0F); };
    const auto going = [&](Control more, Control less) { return both(on[index_of(more)], on[index_of(less)]); };
    const auto arrows = [&](SDL_Scancode more, SDL_Scancode less) { return both(e.free_key(more), e.free_key(less)); };
    const Stick go = stick(gamepad_, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, look_.stick_goes), turn = stick(gamepad_, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, look_.stick_turns);
    if (const bool over = std::hypot(go.x, go.y) > 0.6F; over != e.stick_over) {
        e.stick_over = over;
        if (over) {
            (std::abs(go.x) > std::abs(go.y) ? go.x > 0 ? out.menu.right : out.menu.left : go.y > 0 ? out.menu.down : out.menu.up) = true;
        }
    }
    out.forward = going(Control::forward, Control::back) - go.y;
    out.right = going(Control::right, Control::left) + go.x;
    if (const float length = std::hypot(out.forward, out.right); length > 1) {
        out.forward /= length;
        out.right /= length;
    }
    const auto turned = look_.stick * static_cast<float>(seconds);
    out.turn_right += (turn.x + arrows(SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT)) * turned;
    out.turn_up += (arrows(SDL_SCANCODE_UP, SDL_SCANCODE_DOWN) - turn.y) * turned;
}

}  // namespace engine
