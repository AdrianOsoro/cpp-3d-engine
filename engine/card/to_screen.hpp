// The last picture of a view, put into a window. Used by both windows.
#pragma once

struct SDL_GPUDevice;
struct SDL_Window;

namespace engine {

struct CardView;

// Waits for the screen's beat if the window follows that. Nothing happens if the view has no picture yet, or while the window is minimised.
void to_screen(SDL_GPUDevice* device, SDL_Window* window, const CardView& view);

}  // namespace engine
