// The small window for pictures of a CardRenderer, its mouse and keys played by the test itself. It belongs to SDL's own invisible desktop, so nothing appears.
#include <SDL3/SDL.h>

#include <array>
#include <print>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/card/view_window.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

void push(SDL_Event event, Uint32 type) {
    event.type = type;
    CHECK(SDL_PushEvent(&event));
}
void key(SDL_Keycode code) {
    SDL_Event event{};
    event.key.key = code;
    push(event, SDL_EVENT_KEY_DOWN);
    push(event, SDL_EVENT_KEY_UP);
}
void move(float x, float y, SDL_MouseButtonFlags held) {
    SDL_Event event{};
    event.motion.state = held;
    event.motion.xrel = x, event.motion.yrel = y;
    push(event, SDL_EVENT_MOUSE_MOTION);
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
    CardRenderer renderer(*card);
    ViewWindow window(*card, renderer, "a ball", 320, 200);
    window.read();  // what the desktop tells of a new window
    key(SDLK_N), key(SDLK_LEFT), key(SDLK_LEFT);
    move(5, 5, 0);
    move(3, 1, SDL_BUTTON_LMASK), move(4, -2, SDL_BUTTON_LMASK);
    SDL_Event wheel{};
    wheel.wheel.y = 1.5F;
    push(wheel, SDL_EVENT_MOUSE_WHEEL);
    const ViewWindow::Input input = window.read();
    CHECK((input.keys == std::vector<std::string>{"N", "Left", "Left"}));
    CHECK(input.right == 7 && input.down == -1 && input.nearer == 1.5F && !input.wants_to_close);
    CHECK(window.read().keys.empty());

    CHECK(throws<std::invalid_argument>([&] { window.show(ViewId{}); }));  // nothing has been drawn
    Snapshot snapshot;
    snapshot.add({.at = {0, 1, 0}, .mesh = renderer.keep(ball(32))});
    for (const int width : {window.width(), 100}) {  // as large as the window, and smaller
        renderer.draw(snapshot, std::array{View{.camera = Camera::looking({0, 1, 4}, {0, 1, 0}, 50, width, window.height()), .width = width, .height = window.height()}});
        window.show(ViewId{});
    }
    push({}, SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    CHECK(window.read().wants_to_close);
}
