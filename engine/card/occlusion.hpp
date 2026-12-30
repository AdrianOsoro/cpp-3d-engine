// Soft shade where things stand close together, worked out from the depths of the finished scene: shaders/occlusion.frag.
#pragma once

#include <array>
#include <cstddef>

#include "engine/card/painter_parts.hpp"

namespace engine {

class Occlusion {
public:
    explicit Occlusion(SDL_GPUDevice* device);
    void resize(PictureSize scene);
    // Returns the light with the shade in it. `shift`: of this picture, see TimeSmoother::shift().
    SDL_GPUTexture* run(SDL_GPUCommandBuffer* buffer, const Camera& camera, std::array<float, 2> shift, SDL_GPUTexture* light, SDL_GPUTexture* depth, const CardSampler& nearest);

    // The depths of the last picture, half as wide and an eighth; nullptr before there is one.
    SDL_GPUTexture* half_wide() const { return ran_ ? smaller_[0].get() : nullptr; }
    SDL_GPUTexture* eighth_wide() const { return ran_ ? smaller_[2].get() : nullptr; }

private:
    SDL_GPUDevice* device_;
    CardPipeline shrinks_, looks_, darkens_;
    std::array<CardTexture, 4> smaller_;  // depths, each half as wide as the one before
    CardTexture open_, light_;
    PictureSize size_;
    std::size_t pictures_ = 0;
    bool ran_ = false;
};

}  // namespace engine
