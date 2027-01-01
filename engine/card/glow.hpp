// The faint glow round very bright places, such as the sun and its mirror images. It happens in every lens and every eye: a little of all light
// goes astray. So nothing is chosen for it by brightness; a white wall glows as well, only far too faintly to be seen.
#pragma once

#include <array>

#include "engine/card/enlarger.hpp"
#include "engine/card/painter_parts.hpp"

namespace engine {

struct GlowPrograms {
    explicit GlowPrograms(SDL_GPUDevice* device);
    CardPipeline down, up;
};

class Glow {  // of one view
public:
    explicit Glow(SDL_GPUDevice* device) : device_(device) {}
    // `measured`: someone wants small(), even if there is no glow.
    void use(bool wanted, bool measured, PictureSize scene);
    void shrink(SDL_GPUCommandBuffer* buffer, const GlowPrograms& programs, SDL_GPUTexture* light, const CardSampler& mixing);
    void spread(SDL_GPUCommandBuffer* buffer, const GlowPrograms& programs, const CardSampler& mixing);  // after shrink(); small() is another picture then
    SDL_GPUTexture* picture() const { return glows_ ? steps_[0].get() : nullptr; }  // nothing if not wanted, or if the card had no room for it
    SDL_GPUTexture* small() const { return steps_[3].get(); }  // 1/32 as wide as the scene. Nothing as above

private:
    static constexpr std::size_t kSteps = 6;  // the last is 1/128 of the picture wide, so the glow reaches over about a tenth of it
    SDL_GPUDevice* device_;
    std::array<CardTexture, kSteps> steps_;
    bool glows_ = false;
};

}  // namespace engine
