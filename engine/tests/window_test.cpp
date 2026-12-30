// Keyboard and mouse of the window, played by the test itself. The window belongs to SDL's own invisible desktop, so nothing
// appears and the real mouse and keyboard are left alone.
#include <SDL3/SDL.h>
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <print>
#include <string>
#include <vector>

#include "engine/base/frame_pace.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/sdl_window.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tools/play/keys.hpp"

using namespace engine;
using tools::Action;

namespace {

void key(SDL_Scancode code, bool down, bool repeat = false, SDL_Keymod with = SDL_KMOD_NONE) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = code;
    event.key.down = down;
    event.key.repeat = repeat;
    event.key.mod = with;
    CHECK(SDL_PushEvent(&event));
}
void click(Uint8 button, bool down) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.button = button;
    event.button.down = down;
    CHECK(SDL_PushEvent(&event));
}
void move_mouse(float x, float y) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.xrel = x;
    event.motion.yrel = y;
    CHECK(SDL_PushEvent(&event));
}
void turn_wheel(float notches) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.y = notches;
    CHECK(SDL_PushEvent(&event));
}
void tell(Uint32 type) {
    SDL_Event event{};
    event.type = type;
    CHECK(SDL_PushEvent(&event));
}

void test_keys(SdlWindow& window) {
    key(SDL_SCANCODE_W, true);
    key(SDL_SCANCODE_D, true);
    key(SDL_SCANCODE_SPACE, true);
    key(SDL_SCANCODE_F3, true);
    key(SDL_SCANCODE_F3, false);  // both between two frames: pressed all the same
    Actions a = window.read_actions(0.01);
    CHECK(a.forward > 0.7F && a.right > 0.7F && std::hypot(a.forward, a.right) < 1.0001F);
    CHECK(a.is_held(Action::jump) && a.was_pressed(Action::jump) && a.was_pressed(Control::numbers) && !a.is_held(Control::numbers));
    key(SDL_SCANCODE_SPACE, true, true);  // the keyboard repeats itself
    key(SDL_SCANCODE_D, false);
    a = window.read_actions(0.01);
    CHECK(a.forward == 1 && a.right == 0 && a.is_held(Action::jump) && !a.was_pressed(Action::jump));
    // Two keys for one action: letting go of one does not end it.
    key(SDL_SCANCODE_LCTRL, true);
    key(SDL_SCANCODE_C, true);
    key(SDL_SCANCODE_C, false);
    CHECK(window.read_actions(0.01).is_held(Action::crouch));
    // Opposite keys cancel each other. Without focus nothing stays down.
    key(SDL_SCANCODE_S, true);
    CHECK(window.read_actions(0.01).forward == 0);
    tell(SDL_EVENT_WINDOW_FOCUS_LOST);
    a = window.read_actions(0.01);
    CHECK(a.forward == 0 && !a.is_held(Action::jump) && !a.is_held(Action::crouch));
    key(SDL_SCANCODE_RIGHT, true);
    CHECK(std::abs(window.read_actions(0.02).turn_right - 2 * window.read_actions(0.01).turn_right) < 1e-6F);
    key(SDL_SCANCODE_RIGHT, false);
    key(SDL_SCANCODE_RETURN, true, false, SDL_KMOD_LALT);
    CHECK(window.read_actions(0.01).was_pressed(Control::full_screen));
    key(SDL_SCANCODE_RETURN, false);
    key(SDL_SCANCODE_F4, true);
    CHECK(window.read_actions(0.01).was_pressed(Control::fewer_pixels));
    key(SDL_SCANCODE_F4, false);
    CHECK(!window.read_actions(0.01).wants_to_close);
    tell(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    CHECK(window.read_actions(0.01).wants_to_close);
}

void test_mouse(SdlWindow& window) {
    move_mouse(50, 20);
    Actions a = window.read_actions(0.01);
    CHECK(a.turn_right == 0 && a.turn_up == 0);  // not held, so it does not turn the head
    window.hold_mouse(true);
    CHECK(window.holds_mouse());
    window.read_actions(0.01);
    move_mouse(50, 20);
    move_mouse(50, 0);
    a = window.read_actions(0.01);
    CHECK(std::abs(a.turn_right - 0.22F) < 1e-4F && std::abs(a.turn_up + 0.044F) < 1e-4F);  // down is negative
    window.hold_mouse(false);
    click(SDL_BUTTON_LEFT, true);
    a = window.read_actions(0.01);
    CHECK(a.was_pressed(Action::attack) && a.is_held(Action::attack));
    click(SDL_BUTTON_LEFT, false);
    a = window.read_actions(0.01);
    CHECK(!a.was_pressed(Action::attack) && !a.is_held(Action::attack));
    click(SDL_BUTTON_MIDDLE, true);
    click(SDL_BUTTON_MIDDLE, false);
    a = window.read_actions(0.01);
    CHECK(a.was_pressed(Action::pick) && !a.is_held(Action::pick));
}

void test_row(SdlWindow& window) {
    Actions a = window.read_actions(0.01);
    CHECK(a.slot == -1 && a.scroll == 0);
    key(SDL_SCANCODE_1, true);
    CHECK(window.read_actions(0.01).slot == 0);
    CHECK(window.read_actions(0.01).slot == -1);  // still down, but not pressed again
    key(SDL_SCANCODE_9, true);
    key(SDL_SCANCODE_0, true);
    CHECK(window.read_actions(0.01).slot == 8);
    for (const auto code : {SDL_SCANCODE_1, SDL_SCANCODE_9, SDL_SCANCODE_0}) {
        key(code, false);
    }
    turn_wheel(-1);
    turn_wheel(-1);
    a = window.read_actions(0.01);
    CHECK(a.scroll == 2 && a.menu.scroll == 2);
    turn_wheel(1);
    CHECK(window.read_actions(0.01).scroll == -1);
    // A fine wheel turns by parts of a notch, and none is lost.
    int scrolled = 0;
    for (int i = 0; i < 8; ++i) {
        turn_wheel(-0.25F);
        scrolled += window.read_actions(0.01).scroll;
    }
    CHECK(scrolled == 2);
}

const std::string& pressed_of(const Actions& actions) { return actions.menu.pressed; }

// The player gives keys other work. What they do is told by the actions alone.
void test_bindings(SdlWindow& window) {
    CHECK(window.use_bindings(Bindings(tools::kKeys)).empty());  // every usual name is known here
    Bindings bindings(tools::kKeys);
    CHECK(bindings.bind(control_of(Action::jump), "key J") && bindings.bind(Control::forward, "key Up") && bindings.bind(control_of(Action::attack), "mouse 5"));
    CHECK(bindings.bind(control_of(Action::crouch), "key 1") && bindings.bind(Control::next, "key Tab"));
    key(SDL_SCANCODE_W, true);
    CHECK(window.read_actions(0.01).forward == 1);
    CHECK(window.use_bindings(bindings).empty());
    Actions a = window.read_actions(0.01);
    CHECK(a.forward == 0);  // it was let go by the change
    key(SDL_SCANCODE_W, false);
    key(SDL_SCANCODE_J, true);
    key(SDL_SCANCODE_UP, true);
    key(SDL_SCANCODE_1, true);
    a = window.read_actions(0.01);
    CHECK(a.is_held(Action::jump) && a.was_pressed(Action::jump) && a.forward == 1 && a.turn_up == 0 && a.is_held(Action::crouch) && a.slot == -1 && pressed_of(a) == "key 1");
    for (const auto code : {SDL_SCANCODE_J, SDL_SCANCODE_UP, SDL_SCANCODE_1}) {
        key(code, false);
    }
    key(SDL_SCANCODE_SPACE, true);
    key(SDL_SCANCODE_TAB, true);
    click(SDL_BUTTON_LEFT, true);
    a = window.read_actions(0.01);
    CHECK(!a.is_held(Action::jump) && !a.was_pressed(Action::jump) && a.scroll == 1 && !a.is_held(Action::attack) && pressed_of(a) == "mouse left");
    CHECK(pressed_of(window.read_actions(0.01)).empty());
    key(SDL_SCANCODE_SPACE, false);
    key(SDL_SCANCODE_TAB, false);
    click(SDL_BUTTON_LEFT, false);
    click(SDL_BUTTON_X2, true);
    CHECK(window.read_actions(0.01).is_held(Action::attack));
    click(SDL_BUTTON_X2, false);

    // Whatever can be pressed can be bound, and does then what it should, but for the key that is always the menu.
    int keys = 0;
    for (int i = 1; i < SDL_SCANCODE_COUNT; ++i) {
        const auto code = static_cast<SDL_Scancode>(i);
        key(code, true);
        const std::string name = pressed_of(window.read_actions(0.01));
        key(code, false);
        window.read_actions(0.01);
        Bindings one(tools::kKeys);
        if (name.empty() || !one.bind(control_of(Action::fly), name)) {
            CHECK(name.empty() || code == SDL_SCANCODE_ESCAPE);
            continue;
        }
        CHECK(window.use_bindings(one).empty() && !window.label_of(name).empty());
        key(code, true);
        CHECK(window.read_actions(0.01).is_held(Action::fly));
        key(code, false);
        window.read_actions(0.01);
        ++keys;
    }
    CHECK(keys > 200);
    Bindings wrong(tools::kKeys);
    CHECK(wrong.bind(control_of(Action::fly), "key Spcae"));
    CHECK(window.use_bindings(wrong) == std::vector<std::string>{"key Spcae"});
    key(SDL_SCANCODE_ESCAPE, true);
    CHECK(window.read_actions(0.01).was_pressed(Control::menu));
    key(SDL_SCANCODE_ESCAPE, false);
    CHECK(window.label_of("mouse left") == "Left button" && window.label_of("pad a") == "A" && window.label_of("key Space") == "Space" && window.label_of("key Spcae") == "key Spcae");
    window.use_bindings(Bindings(tools::kKeys));
    window.read_actions(0);
}

// A gamepad that SDL itself invents.
SDL_JoystickID plug_in_gamepad() {
    SDL_VirtualJoystickDesc about;
    SDL_INIT_INTERFACE(&about);
    about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    about.naxes = SDL_GAMEPAD_AXIS_COUNT;
    about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    about.name = "a gamepad of the test";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&about);
    CHECK(id != 0);
    return id;
}

// Two are there, and the one in use is pulled out: the other goes on. Then that one too, and one comes back.
void test_two_gamepads(SdlWindow& window) {
    const auto jumps = [&](SDL_JoystickID id) {
        SDL_Joystick* const pad = SDL_GetJoystickFromID(id);
        if (pad == nullptr) {  // nobody has opened it
            return false;
        }
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true));
        const bool does = window.read_actions(0.01).was_pressed(Action::jump);
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, false));
        window.read_actions(0.01);
        return does;
    };
    const SDL_JoystickID first = plug_in_gamepad(), second = plug_in_gamepad();
    window.read_actions(0.01);
    CHECK(jumps(first) != jumps(second));
    const SDL_JoystickID used = jumps(first) ? first : second, other = used == first ? second : first;
    CHECK(SDL_DetachVirtualJoystick(used));
    window.read_actions(0.01);
    CHECK(jumps(other));
    CHECK(SDL_DetachVirtualJoystick(other));
    window.read_actions(0.01);
    CHECK(window.read_actions(0.01).forward == 0);
    const SDL_JoystickID again = plug_in_gamepad();
    window.read_actions(0.01);
    CHECK(jumps(again) && SDL_DetachVirtualJoystick(again));
    window.read_actions(0.01);
}

void test_gamepad(SdlWindow& window) {
    const SDL_JoystickID id = plug_in_gamepad();
    window.read_actions(0.01);
    SDL_Joystick* const pad = SDL_GetJoystickFromID(id);
    CHECK(pad != nullptr);  // the window has opened it
    const auto rest = [&] {
        CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN) && SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN));
    };
    rest();
    window.read_actions(0.01);
    CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true));
    Actions a = window.read_actions(0.01);
    CHECK(a.is_held(Action::jump) && a.was_pressed(Action::jump) && pressed_of(a) == "pad a" && a.menu.choose);
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX) && SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTY, SDL_JOYSTICK_AXIS_MIN));
    a = window.read_actions(0.01);
    CHECK(a.is_held(Action::attack) && a.was_pressed(Action::attack) && pressed_of(a) == "pad righttrigger" && a.forward > 0.99F);
    a = window.read_actions(0.01);
    CHECK(a.is_held(Action::attack) && !a.was_pressed(Action::attack));
    Bindings bindings(tools::kKeys);
    CHECK(bindings.bind(control_of(Action::jump), "pad righttrigger") && bindings.bind(Control::next, "pad a"));
    CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, false));
    rest();
    window.read_actions(0.01);
    CHECK(window.use_bindings(bindings).empty());
    CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true) && SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX));
    a = window.read_actions(0.01);
    CHECK(a.is_held(Action::jump) && !a.is_held(Action::attack) && a.scroll == 1);
    CHECK(SDL_DetachVirtualJoystick(id));  // pulled out in the middle of the game
    window.read_actions(0.01);
    a = window.read_actions(0.01);
    CHECK(!a.is_held(Action::jump) && a.forward == 0);
    window.use_bindings(Bindings(tools::kKeys));
}

// The same keys as a menu reads them, and typed letters.
void test_menu(SdlWindow& window) {
    window.hold_mouse(false);
    window.read_actions(0);
    key(SDL_SCANCODE_DOWN, true);
    CHECK(window.read_actions(0.01).menu.down);
    key(SDL_SCANCODE_DOWN, true, true);
    MenuInput menu = window.read_actions(0.01).menu;
    CHECK(menu.down && !menu.up && !menu.choose && !menu.back);  // held, it goes on
    key(SDL_SCANCODE_DOWN, false);
    key(SDL_SCANCODE_RETURN, true, false, SDL_KMOD_LALT);
    CHECK(!window.read_actions(0.01).menu.choose);  // that is full screen
    key(SDL_SCANCODE_RETURN, true);
    CHECK(window.read_actions(0.01).menu.choose);
    key(SDL_SCANCODE_RETURN, true, true);
    menu = window.read_actions(0.01).menu;
    CHECK(!menu.choose && !menu.down);
    key(SDL_SCANCODE_RETURN, false);
    key(SDL_SCANCODE_ESCAPE, true);
    key(SDL_SCANCODE_ESCAPE, false);
    CHECK(window.read_actions(0.01).menu.back);

    window.take_text(true);
    for (const char* const letters : {"M", "\u0101", "o"}) {
        SDL_Event event{};
        event.type = SDL_EVENT_TEXT_INPUT;
        event.text.text = letters;
        CHECK(SDL_PushEvent(&event));
    }
    CHECK(window.read_actions(0.01).menu.typed == "M\u0101o");
    window.take_text(false);

    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = 30;
    event.motion.y = 40;
    CHECK(SDL_PushEvent(&event));
    menu = window.read_actions(0.01).menu;
    CHECK(menu.pointer_moved && !menu.clicked && menu.pointer_x == 30 && menu.pointer_y == 40);
    click(SDL_BUTTON_LEFT, true);
    CHECK(window.read_actions(0.01).menu.clicked);
    click(SDL_BUTTON_LEFT, false);
    window.hold_mouse(true);
    window.read_actions(0);
    click(SDL_BUTTON_LEFT, true);
    move_mouse(5, 10);
    window.look_by({.mouse = 0.01F, .mouse_turned = true});
    const Actions held = window.read_actions(0.01);
    CHECK(!held.menu.clicked && !held.menu.pointer_moved && std::abs(held.turn_up - 0.1F) < 1e-5F && std::abs(held.turn_right - 0.05F) < 1e-5F);
    click(SDL_BUTTON_LEFT, false);
    window.look_by({});
    window.hold_mouse(false);
    window.read_actions(0);
}

void test_showing(SdlWindow& window, CardPainter& painter) {
    window.show();  // nothing drawn yet
    for (int i = 0; i < 5; ++i) {
        painter.resize(window.width(), window.height() - i);
        painter.draw({}, {});
        window.show();
    }
    CHECK(window.width() > 0 && window.height() > 0 && window.beat() >= 0 && window.beat() < 1);
}

// Showing pictures at once or by the beat, changed while pictures are on their way, and with the size changing too.
void test_beat(SdlWindow& window, CardPainter& painter) {
    for (int i = 0; i < 12; ++i) {
        const bool follow = i % 2 == 1;
        CHECK(window.follow_beat(follow) || !follow);  // only the beat is there on every screen
        painter.resize(window.width() - i % 3, window.height());
        painter.draw({}, {});
        window.show();
        window.show();
    }
    CHECK(window.follow_beat(true));
}

void test_hidden(SdlWindow& window, SDL_Window* real) {
    CHECK(window.visible());
    CHECK(SDL_HideWindow(real));
    window.read_actions(0.01);
    CHECK(!window.visible());
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    const Stopwatch watch;
    window.read_actions(0.01);
    CHECK(watch.milliseconds() > 50);  // it rests
    key(SDL_SCANCODE_E, true);
    CHECK(window.read_actions(0.01).was_pressed(Action::use));  // and loses nothing
}

// The main loop of a game, as in engine/tools/play.cpp.
struct Loop {
    SdlWindow& window;
    CardPainter& painter;
    FramePace pace = {};
    Stopwatch clock = {};
    int drawn = 0;

    FramePace::Frame frame() {
        sleep_exactly(pace.wait(clock.seconds()));
        const FramePace::Frame now = pace.next(clock.seconds());
        window.read_actions(now.world);
        CHECK(now.world >= 0 && now.world <= FramePace::kLongestStep);
        if (!window.visible()) {
            return now;
        }
        if (painter.width() != window.width() || painter.height() != window.height()) {
            painter.resize(window.width(), window.height());
        }
        painter.draw({}, {});
        window.show();
        ++drawn;
        return now;
    }
};

// Everything a desktop does to a window, again and again and in any order. SDL's invisible desktop obeys only some of the calls, so
// the news of the others is told as an event.
void test_storm(SdlWindow& window, CardPainter& painter, SDL_Window* real) {
    Loop loop{window, painter};
    Dice dice;
    const auto any = [&](int most) { return static_cast<int>(dice.next(static_cast<std::uint32_t>(most))); };
    for (int i = 0; i < 400; ++i) {
        switch (any(12)) {
            case 0: SDL_SetWindowSize(real, 1 + any(900), 1 + any(600)); break;
            case 1: SDL_SetWindowSize(real, 1, 1); break;
            case 2: SDL_HideWindow(real); break;
            case 3: SDL_MinimizeWindow(real); break;
            case 4: window.fill_screen(any(2) == 0); break;
            case 5: tell(SDL_EVENT_WINDOW_FOCUS_LOST); break;
            case 6: tell(SDL_EVENT_WINDOW_FOCUS_GAINED); break;
            case 7: tell(any(2) == 0 ? SDL_EVENT_WINDOW_DISPLAY_CHANGED : SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED); break;
            case 8: tell(any(2) == 0 ? SDL_EVENT_DISPLAY_REMOVED : SDL_EVENT_DISPLAY_ADDED); break;
            case 9: window.follow_beat(any(2) == 0); break;
            case 10: window.hold_mouse(any(2) == 0); break;
            default: key(SDL_SCANCODE_W, any(2) == 0); break;
        }
        if (!window.visible() && any(3) != 0) {  // mostly soon seen again, or the test would only wait
            SDL_ShowWindow(real);
            SDL_RestoreWindow(real);
        }
        loop.frame();
        CHECK(window.width() > 0 && window.height() > 0 && window.beat() >= 0 && window.beat() < 1);
    }
    CHECK(loop.drawn > 200);
    window.fill_screen(false);
    window.hold_mouse(false);
    window.follow_beat(true);
    SDL_ShowWindow(real);
    SDL_RestoreWindow(real);
    SDL_SetWindowSize(real, 320, 200);
    tell(SDL_EVENT_WINDOW_FOCUS_LOST);
    loop.frame();
    CHECK(window.visible() && window.width() == 320 && window.height() == 200 && painter.width() == 320);
}

// The computer sleeps in the middle of a frame: the whole program stands still, and its clock goes on.
void test_sleep(SdlWindow& window, CardPainter& painter) {
    Loop loop{window, painter};
    for (int i = 0; i < 5; ++i) {
        loop.frame();
    }
    key(SDL_SCANCODE_W, true);
    const Stopwatch watch;  // before the other one is there, who may be quicker than the next line here
    const pid_t me = ::getpid(), other = ::fork();
    CHECK(other >= 0);
    if (other == 0) {  // it does nothing but stop this one, and wake it again
        ::kill(me, SIGSTOP);
        ::usleep(1500000);
        ::kill(me, SIGCONT);
        ::_exit(0);
    }
    double longest = 0, moved = 0;
    int halts = 0;
    while (watch.seconds() < 2) {
        const FramePace::Frame frame = loop.frame();
        longest = std::max(longest, frame.passed);
        moved += frame.world;
        halts += frame.halted ? 1 : 0;
    }
    CHECK(::waitpid(other, nullptr, 0) == other);
    CHECK(longest > 1.4 && halts >= 1 && moved < watch.seconds() - 1.3);  // the world slept too
    CHECK(window.read_actions(0.01).forward == 1);  // the key is still down: nobody said otherwise
    key(SDL_SCANCODE_W, false);
    window.read_actions(0);
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return 77;
    }
    keep_driver_loaded();
    CHECK(std::string_view(SDL_GetCurrentVideoDriver()) == "offscreen");
    CardPainter painter(*card, 64, 64, 4);
    SdlWindow window(*card, painter, "test", 320, 200);
    window.use_bindings(Bindings(tools::kKeys));
    window.read_actions(0);
    test_keys(window);
    test_mouse(window);
    test_row(window);
    test_menu(window);
    test_showing(window, painter);
    test_bindings(window);
    test_gamepad(window);
    test_two_gamepads(window);
    test_beat(window, painter);
    int count = 0;
    SDL_Window** const all = SDL_GetWindows(&count);
    CHECK(count == 1);
    test_storm(window, painter, all[0]);
    test_sleep(window, painter);
    test_hidden(window, all[0]);
    SDL_free(all);
    std::println("keys, mouse, the row, showing and hiding are right");
}
