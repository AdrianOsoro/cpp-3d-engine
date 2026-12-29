#include "engine/card/sdl_window.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

#include "engine/base/profiler.hpp"
#include "engine/card/painter_parts.hpp"

namespace engine {

namespace {

constexpr float kStickRest = 0.15F;       // a stick at rest is never quite in the middle
constexpr Sint32 kHiddenWait = 100;       // milliseconds
constexpr float kTriggerPulled = 0.4F;

// By the key's place on the keyboard, not by its letter: W A S D stay together on every keyboard.
std::optional<Action> action_of(SDL_Scancode key) {
    switch (key) {
        case SDL_SCANCODE_SPACE: return Action::jump;
        case SDL_SCANCODE_LCTRL:
        case SDL_SCANCODE_C: return Action::crouch;
        case SDL_SCANCODE_LSHIFT:
        case SDL_SCANCODE_RSHIFT: return Action::sprint;
        case SDL_SCANCODE_E: return Action::use;
        case SDL_SCANCODE_F: return Action::fly;
        case SDL_SCANCODE_ESCAPE: return Action::menu;
        case SDL_SCANCODE_F11: return Action::full_screen;
        case SDL_SCANCODE_F3: return Action::numbers;
        case SDL_SCANCODE_F6: return Action::borders;
        case SDL_SCANCODE_F4: return Action::fewer_pixels;
        case SDL_SCANCODE_F8: return Action::trace;
        default: return std::nullopt;
    }
}

std::optional<Action> action_of(SDL_GamepadButton button) {
    switch (button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return Action::jump;
        case SDL_GAMEPAD_BUTTON_EAST: return Action::crouch;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return Action::sprint;
        case SDL_GAMEPAD_BUTTON_WEST: return Action::use;
        case SDL_GAMEPAD_BUTTON_NORTH: return Action::fly;
        case SDL_GAMEPAD_BUTTON_START: return Action::menu;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return Action::pick;
        case SDL_GAMEPAD_BUTTON_BACK: return Action::numbers;
        default: return std::nullopt;
    }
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

struct Stick {
    float x = 0, y = 0;
};
// From 0 at the edge of the resting place to 1 all the way over, in every direction alike.
Stick stick(SDL_Gamepad* pad, SDL_GamepadAxis x_axis, SDL_GamepadAxis y_axis) {
    if (pad == nullptr) {
        return {};
    }
    constexpr float kMost = SDL_JOYSTICK_AXIS_MAX;
    const float x = static_cast<float>(SDL_GetGamepadAxis(pad, x_axis)) / kMost, y = static_cast<float>(SDL_GetGamepadAxis(pad, y_axis)) / kMost;
    const float length = std::hypot(x, y);
    if (length < kStickRest) {
        return {};
    }
    const float share = std::min(1.0F, (length - kStickRest) / (1 - kStickRest)) / length;
    return {x * share, y * share};
}

}  // namespace

// What is down is counted, not just noted: Ctrl and C both crouch, and letting go of one must not end it. It is kept from
// events alone, so that nothing is lost between two frames and tests can play a keyboard.
struct SdlWindow::Events {
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
    bool left_click = false, right_click = false, middle_click = false;
    float wheel = 0;  // what is left of a notch: fine wheels turn by parts of one
    bool stick_over = false;  // it counts in a menu once each time it is pushed

    bool key(SDL_Scancode code) const { return keys[static_cast<std::size_t>(code)]; }
    void let_all_go() { *this = {}; }
};

SdlWindow::SdlWindow(Card& card, CardPainter& painter, const char* title, int width, int height, const LookRules& look)
    : painter_(painter), look_(look), events_(std::make_unique<Events>()) {
    window_ = check(SDL_CreateWindow(title, width, height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY), "no window");
    if (!SDL_ClaimWindowForGPUDevice(card.device(), window_)) {
        const std::string why = SDL_GetError();
        SDL_DestroyWindow(window_);
        throw std::runtime_error("the graphics card cannot draw in the window: " + why);
    }
    // Two pictures on their way: enough to keep the card busy, and what the player does shows without much delay.
    SDL_SetGPUAllowedFramesInFlight(card.device(), 2);
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);  // without one the game is still playable, so a failure does not matter
}

SdlWindow::~SdlWindow() {
    if (gamepad_ != nullptr) {
        SDL_CloseGamepad(gamepad_);
    }
    if (SDL_WasInit(SDL_INIT_GAMEPAD) != 0) {
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    }
    SDL_GPUDevice* const device = painter_.parts_->device;
    SDL_WaitForGPUIdle(device);
    SDL_ReleaseWindowFromGPUDevice(device, window_);
    SDL_DestroyWindow(window_);
}

int SdlWindow::width() const {
    int wide = 0;
    SDL_GetWindowSizeInPixels(window_, &wide, nullptr);
    return std::max(1, wide);
}
int SdlWindow::height() const {
    int high = 0;
    SDL_GetWindowSizeInPixels(window_, nullptr, &high);
    return std::max(1, high);
}
bool SdlWindow::visible() const { return (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)) == 0; }
// What was asked for counts, also where the desktop cannot hide the mouse: it then still turns the head.
void SdlWindow::hold_mouse(bool hold) {
    mouse_held_ = hold;
    SDL_SetWindowRelativeMouseMode(window_, hold);
}
bool SdlWindow::holds_mouse() const { return mouse_held_; }
void SdlWindow::take_text(bool take) {
    if (take != SDL_TextInputActive(window_)) {
        take ? SDL_StartTextInput(window_) : SDL_StopTextInput(window_);
    }
}
void SdlWindow::fill_screen(bool fill) { SDL_SetWindowFullscreen(window_, fill); }
bool SdlWindow::fills_screen() const { return (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0; }

bool SdlWindow::follow_beat(bool follow) {
    SDL_GPUDevice* const device = painter_.parts_->device;
    SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;
    if (!follow) {
        // MAILBOX does not tear, but it does not wait either.
        const auto can = [&](SDL_GPUPresentMode one) { return SDL_WindowSupportsGPUPresentMode(device, window_, one); };
        if (!can(SDL_GPU_PRESENTMODE_IMMEDIATE) && !can(SDL_GPU_PRESENTMODE_MAILBOX)) {
            return false;
        }
        mode = can(SDL_GPU_PRESENTMODE_IMMEDIATE) ? SDL_GPU_PRESENTMODE_IMMEDIATE : SDL_GPU_PRESENTMODE_MAILBOX;
    }
    return SDL_SetGPUSwapchainParameters(device, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode);
}

double SdlWindow::beat() const {
    const SDL_DisplayMode* const mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_));
    return mode != nullptr && mode->refresh_rate > 0 ? 1 / static_cast<double>(mode->refresh_rate) : 0;
}

void SdlWindow::open_gamepad(unsigned id) {
    if (gamepad_ == nullptr) {
        gamepad_ = SDL_OpenGamepad(id);
    }
}

Actions SdlWindow::read_actions(double seconds) {
    Actions out;
    Events& e = *events_;
    const auto press = [&](std::optional<Action> action) {
        if (action) {
            out.pressed[static_cast<std::size_t>(*action)] = true;
        }
    };
    const auto point = [&](float x, float y) {  // the mouse counts in the desktop's units
        const float sharp = SDL_GetWindowPixelDensity(window_);
        out.menu.pointer_x = static_cast<int>(x * sharp);
        out.menu.pointer_y = static_cast<int>(y * sharp);
    };
    if (!visible()) {
        SDL_WaitEventTimeout(nullptr, kHiddenWait);  // the event stays in the queue
    }
    for (SDL_Event event; SDL_PollEvent(&event);) {
        switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: out.wants_to_close = true; break;
            case SDL_EVENT_WINDOW_FOCUS_LOST: e.let_all_go(); break;  // keys let go elsewhere are never told to us
            case SDL_EVENT_KEY_DOWN:
                note(out.menu, event.key);
                if (!event.key.repeat && event.key.scancode < SDL_SCANCODE_COUNT) {
                    e.keys[static_cast<std::size_t>(event.key.scancode)] = true;
                    if (event.key.scancode >= SDL_SCANCODE_1 && event.key.scancode <= SDL_SCANCODE_9) {
                        out.slot = event.key.scancode - SDL_SCANCODE_1;
                    }
                    press(event.key.scancode == SDL_SCANCODE_RETURN && (event.key.mod & SDL_KMOD_ALT) != 0 ? Action::full_screen : action_of(event.key.scancode));
                }
                break;
            case SDL_EVENT_KEY_UP:
                if (event.key.scancode < SDL_SCANCODE_COUNT) {
                    e.keys[static_cast<std::size_t>(event.key.scancode)] = false;
                }
                break;
            case SDL_EVENT_TEXT_INPUT: out.menu.typed += event.text.text; break;
            case SDL_EVENT_MOUSE_MOTION:
                if (!holds_mouse()) {
                    point(event.motion.x, event.motion.y);
                    out.menu.pointer_moved = true;
                } else {
                    out.turn_right += event.motion.xrel * look_.mouse;
                    out.turn_up -= event.motion.yrel * look_.mouse * (look_.mouse_turned ? -1.0F : 1.0F);
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT) {
                    const bool left = event.button.button == SDL_BUTTON_LEFT;
                    (left ? e.left_click : e.right_click) = event.button.down;
                    if (event.button.down && left && !holds_mouse()) {
                        point(event.button.x, event.button.y);
                        out.menu.clicked = true;
                    }
                    if (event.button.down) {
                        press(left ? Action::attack : Action::use);
                    }
                } else if (event.button.button == SDL_BUTTON_MIDDLE) {
                    e.middle_click = event.button.down;
                    if (event.button.down) {
                        press(Action::pick);
                    }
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
                    e.buttons = {};
                }
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                if (event.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) {
                    e.buttons[event.gbutton.button] = event.gbutton.down;
                    if (event.gbutton.down) {
                        note(out.menu, static_cast<SDL_GamepadButton>(event.gbutton.button));
                        press(action_of(static_cast<SDL_GamepadButton>(event.gbutton.button)));
                        out.scroll += event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ? 1 : event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ? -1 : 0;
                    }
                }
                break;
            default: break;
        }
    }

    const auto hold = [&](Action action) { out.held[static_cast<std::size_t>(action)] = true; };
    for (std::size_t i = 0; i < e.keys.size(); ++i) {
        if (const auto action = action_of(static_cast<SDL_Scancode>(i)); e.keys[i] && action) {
            hold(*action);
        }
    }
    for (std::size_t i = 0; i < e.buttons.size(); ++i) {
        if (const auto action = action_of(static_cast<SDL_GamepadButton>(i)); e.buttons[i] && action) {
            hold(*action);
        }
    }
    if (e.left_click) {
        hold(Action::attack);
    }
    if (e.right_click) {
        hold(Action::use);
    }
    if (e.middle_click) {
        hold(Action::pick);
    }
    const auto trigger = [&](SDL_GamepadAxis axis) { return gamepad_ != nullptr && static_cast<float>(SDL_GetGamepadAxis(gamepad_, axis)) > kTriggerPulled * SDL_JOYSTICK_AXIS_MAX; };
    if (trigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
        hold(Action::attack);
    }
    if (trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) {
        hold(Action::use);
    }

    const auto keys = [&](SDL_Scancode more, SDL_Scancode less) { return (e.key(more) ? 1.0F : 0.0F) - (e.key(less) ? 1.0F : 0.0F); };
    const Stick go = stick(gamepad_, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY), turn = stick(gamepad_, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY);
    if (const bool over = std::hypot(go.x, go.y) > 0.6F; over != e.stick_over) {
        e.stick_over = over;
        if (over) {
            (std::abs(go.x) > std::abs(go.y) ? go.x > 0 ? out.menu.right : out.menu.left : go.y > 0 ? out.menu.down : out.menu.up) = true;
        }
    }
    out.forward = keys(SDL_SCANCODE_W, SDL_SCANCODE_S) - go.y;
    out.right = keys(SDL_SCANCODE_D, SDL_SCANCODE_A) + go.x;
    if (const float length = std::hypot(out.forward, out.right); length > 1) {
        out.forward /= length;
        out.right /= length;
    }
    const auto turned = look_.stick * static_cast<float>(seconds);
    out.turn_right += (turn.x + keys(SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT)) * turned;
    out.turn_up += (keys(SDL_SCANCODE_UP, SDL_SCANCODE_DOWN) - turn.y) * turned;
    return out;
}

void SdlWindow::show() {
    CardPainter::Parts& p = *painter_.parts_;
    if (!p.drawn) {
        return;
    }
    const Timed timed("wait for the screen");
    SDL_GPUCommandBuffer* const buffer = check(SDL_AcquireGPUCommandBuffer(p.device), "the graphics card");
    SDL_GPUTexture* screen = nullptr;
    Uint32 wide = 0, high = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(buffer, window_, &screen, &wide, &high)) {
        SDL_CancelGPUCommandBuffer(buffer);
        fail("the window");
    }
    if (screen != nullptr) {  // there is none while the window is minimised
        SDL_GPUBlitInfo info{};
        info.source.texture = p.picture.get();
        info.source.w = static_cast<Uint32>(p.width);
        info.source.h = static_cast<Uint32>(p.height);
        info.destination.texture = screen;
        info.destination.w = wide;
        info.destination.h = high;
        info.load_op = SDL_GPU_LOADOP_DONT_CARE;
        info.filter = info.source.w == wide && info.source.h == high ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
        blit(buffer, "to the screen", info);
    }
    check(SDL_SubmitGPUCommandBuffer(buffer), "the graphics card did not take the picture");
}

}  // namespace engine
