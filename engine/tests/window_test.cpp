// Keyboard and mouse of the window, played by the test itself. The window belongs to SDL's own invisible desktop, so nothing
// appears and the real mouse and keyboard are left alone.
#include <SDL3/SDL.h>

#include <cmath>
#include <print>

#include "engine/base/timing.hpp"
#include "engine/card/sdl_window.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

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
    CHECK(a.is_held(Action::jump) && a.was_pressed(Action::jump) && a.was_pressed(Action::numbers) && !a.is_held(Action::numbers));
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
    CHECK(window.read_actions(0.01).was_pressed(Action::full_screen));
    key(SDL_SCANCODE_RETURN, false);
    key(SDL_SCANCODE_F4, true);
    CHECK(window.read_actions(0.01).was_pressed(Action::fewer_pixels));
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
    window.read_actions(0);
    test_keys(window);
    test_mouse(window);
    test_row(window);
    test_menu(window);
    test_showing(window, painter);
    int count = 0;
    SDL_Window** const all = SDL_GetWindows(&count);
    CHECK(count == 1);
    test_hidden(window, all[0]);
    SDL_free(all);
    std::println("keys, mouse, the row, showing and hiding are right");
}
