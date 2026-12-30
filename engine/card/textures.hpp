// Pictures for surfaces, on the graphics card. Those of one size lie in one array, each in a layer of its own, so that they never mix.
#pragma once

#include <cstdint>
#include <span>

#include "engine/base/handles.hpp"
#include "engine/card/parts.hpp"
#include "engine/platform/screen.hpp"
#include "engine/view/texture.hpp"

namespace engine {

class Textures {
public:
    explicit Textures(SDL_GPUDevice* device);

    TextureHandle keep(std::span<const Image> layers);
    void forget(TextureHandle textures);
    // For the next draw. TextureHandle{} and one that was given back are plain white.
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures) const;
    std::uint32_t layers(TextureHandle textures) const;  // how many it has; 1 for the plain white

private:
    struct Kept {
        CardTexture texture;
        std::uint32_t layers = 0;
    };
    Kept sent(std::span<const Image> layers) const;

    SDL_GPUDevice* device_;
    CardSampler sampler_;
    Kept white_;
    Handles<TextureHandle, Kept> kept_;
};

}  // namespace engine
