#include "engine/card/to_screen.hpp"

#include "engine/base/profiler.hpp"
#include "engine/card/view_state.hpp"

namespace engine {

void to_screen(SDL_GPUDevice* device, SDL_Window* window, const CardView& view) {
    if (!view.drawn) {
        return;
    }
    const Timed timed("wait for the screen");
    Commands work(device);
    SDL_GPUCommandBuffer* const buffer = work.get();
    SDL_GPUTexture* screen = nullptr;
    Uint32 wide = 0, high = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(buffer, window, &screen, &wide, &high)) {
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
