#include "engine/card/view_window.hpp"

#include <algorithm>

#include "engine/card/parts.hpp"
#include "engine/card/to_screen.hpp"

namespace engine {

ViewWindow::ViewWindow(Card& card, const CardRenderer& renderer, const std::string& title, int width, int height)
    : card_(card), renderer_(renderer), window_(check(SDL_CreateWindow(title.c_str(), width, height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY), "no window")) {
    if (!SDL_ClaimWindowForGPUDevice(card.device(), window_)) {
        const std::string why = SDL_GetError();
        SDL_DestroyWindow(window_);
        throw std::runtime_error("the graphics card cannot draw in the window: " + why);
    }
    SDL_SetGPUAllowedFramesInFlight(card.device(), 2);  // as SdlWindow
}

ViewWindow::~ViewWindow() {
    SDL_WaitForGPUIdle(card_.device());
    SDL_ReleaseWindowFromGPUDevice(card_.device(), window_);
    SDL_DestroyWindow(window_);
}

int ViewWindow::width() const {
    int wide = 0;
    SDL_GetWindowSizeInPixels(window_, &wide, nullptr);
    return std::max(1, wide);
}
int ViewWindow::height() const {
    int high = 0;
    SDL_GetWindowSizeInPixels(window_, nullptr, &high);
    return std::max(1, high);
}
bool ViewWindow::visible() const { return (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)) == 0; }
void ViewWindow::call(const std::string& title) { SDL_SetWindowTitle(window_, title.c_str()); }

ViewWindow::Input ViewWindow::read() {
    constexpr int kHiddenWait = 100;  // milliseconds
    if (!visible()) {
        SDL_WaitEventTimeout(nullptr, kHiddenWait);  // the event stays in the queue
    }
    Input out;
    for (SDL_Event event; SDL_PollEvent(&event);) {
        take(event, out);
    }
    return out;
}

void ViewWindow::take(const SDL_Event& event, Input& into) {
    switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: into.wants_to_close = true; break;
        case SDL_EVENT_KEY_DOWN: into.keys.emplace_back(SDL_GetKeyName(event.key.key)); break;
        case SDL_EVENT_MOUSE_MOTION:
            if (event.motion.state != 0) {  // the buttons that are held
                into.right += event.motion.xrel, into.down += event.motion.yrel;
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL: into.nearer += event.wheel.y; break;
        default: break;
    }
}

void ViewWindow::show(ViewId view) { to_screen(card_.device(), window_, renderer_.drawn(view)); }

}  // namespace engine
