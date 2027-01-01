// Soft shade where things stand close together, worked out from the depths of the finished scene: shaders/occlusion.frag.
#pragma once

#include <array>
#include <cstddef>

#include "engine/card/enlarger.hpp"
#include "engine/card/painter_parts.hpp"

namespace engine {

struct OcclusionPrograms {
    explicit OcclusionPrograms(SDL_GPUDevice* device);
    CardPipeline shrinks, looks, darkens;
};

class Occlusion {  // of one view
public:
    explicit Occlusion(SDL_GPUDevice* device) : device_(device) {}
    void resize(PictureSize scene);
    // Returns the light with the shade in it. It is for what hides all behind it: what lets light through is drawn into that light afterwards, or
    // the shade of what lies behind would fall on it too. `shift`: of this picture, see TimeSmoother::shift().
    SDL_GPUTexture* run(SDL_GPUCommandBuffer* buffer, const OcclusionPrograms& programs, const Camera& camera, std::array<float, 2> shift, SDL_GPUTexture* light, SDL_GPUTexture* depth, const CardSampler& nearest);
    // Afterwards, if something more has left its depth: the next picture mirrors that too.
    void look_again(SDL_GPUCommandBuffer* buffer, const OcclusionPrograms& programs, SDL_GPUTexture* depth, const CardSampler& nearest);
    void handed_in();

    // The depths of the last picture that was handed in, half as wide and an eighth; nullptr before there is one.
    SDL_GPUTexture* half_wide() const { return there_ ? smaller_[1 - at_][0].get() : nullptr; }
    SDL_GPUTexture* eighth_wide() const { return there_ ? smaller_[1 - at_][2].get() : nullptr; }

private:
    SDL_GPUDevice* device_;
    using Smaller = std::array<CardTexture, 4>;  // depths, each half as wide as the one before
    std::array<Smaller, 2> smaller_;             // of this picture and of the last: what is drawn after run() still mirrors the last
    std::size_t at_ = 0;                         // those of this picture
    CardTexture open_, light_;
    PictureSize size_;
    std::size_t pictures_ = 0;
    bool ran_ = false, there_ = false;  // in this picture; in the last one
};

}  // namespace engine
