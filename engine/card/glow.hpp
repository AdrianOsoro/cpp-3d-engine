// The faint glow round very bright places, such as the sun and its mirror images. It happens in every lens and every eye: a little of all light
// goes astray. So nothing is chosen for it by brightness; a white wall glows as well, only far too faintly to be seen.
#pragma once

#include <array>

#include "engine/card/painter_parts.hpp"

namespace engine {

class Glow {
public:
    explicit Glow(SDL_GPUDevice* device);  // makes its pipelines at once, so that no frame has to wait for them
    void use(bool wanted, PictureSize scene);
    void run(SDL_GPUCommandBuffer* buffer, SDL_GPUTexture* light, const CardSampler& mixing);
    SDL_GPUTexture* picture() const { return steps_[0].get(); }  // nothing if not wanted, or if the card had no room for it

private:
    static constexpr std::size_t kSteps = 6;  // the last is 1/128 of the picture wide, so the glow reaches over about a tenth of it
    SDL_GPUDevice* device_;
    CardPipeline down_, up_;
    std::array<CardTexture, kSteps> steps_;
};

}  // namespace engine
