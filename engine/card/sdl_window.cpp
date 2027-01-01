#include "engine/card/sdl_window.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

#include "engine/base/profiler.hpp"
#include "engine/card/sdl_input.hpp"
#include "engine/card/view_state.hpp"

namespace engine {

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
    SdlWindow::use_bindings(Bindings());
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

void SdlWindow::show() {
    const CardPainter::Parts& p = *painter_.parts_;
    const CardPainter::ViewState& view = *p.first_view;
    if (!view.drawn) {
        return;
    }
    const Timed timed("wait for the screen");
    Commands work(p.device);
    SDL_GPUCommandBuffer* const buffer = work.get();
    SDL_GPUTexture* screen = nullptr;
    Uint32 wide = 0, high = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(buffer, window_, &screen, &wide, &high)) {
        fail("the window");
    }
    if (screen != nullptr) {  // there is none while the window is minimised
        SDL_GPUBlitInfo info{};
        info.source.texture = view.picture.get();
        info.source.w = static_cast<Uint32>(view.width);
        info.source.h = static_cast<Uint32>(view.height);
        info.destination.texture = screen;
        info.destination.w = wide;
        info.destination.h = high;
        info.load_op = SDL_GPU_LOADOP_DONT_CARE;
        info.filter = info.source.w == wide && info.source.h == high ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
        blit(buffer, "to the screen", info);
    }
    work.hand_in("the graphics card did not take the picture");
}

}  // namespace engine
