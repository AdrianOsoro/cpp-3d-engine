// The step that makes a finished picture larger, so that the scene can be drawn with fewer pixels than the window has. Behind
// a line of its own: a better method can take its place, and nothing else needs to know.
#pragma once

#include <memory>

#include "engine/card/card_painter.hpp"
#include "engine/card/parts.hpp"

namespace engine {

struct PictureSize {
    int width = 0, height = 0;
};

class Enlarger {
public:
    virtual ~Enlarger() = default;
    // Before the first run() and after each change of a size.
    virtual void resize(PictureSize from, PictureSize to) = 0;
    // Both pictures hold what a screen shows, 0 to 1 in each colour, with smooth edges.
    virtual void run(SDL_GPUCommandBuffer* buffer, SDL_GPUTexture* from, SDL_GPUTexture* to) = 0;
};

std::unique_ptr<Enlarger> make_enlarger(Enlarge how, SDL_GPUDevice* device);

}  // namespace engine
