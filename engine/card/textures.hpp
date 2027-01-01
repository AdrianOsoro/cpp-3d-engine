// Pictures for surfaces, on the graphics card. Those of one size lie in one array, each in a layer of its own, so that they never mix.
#pragma once

#include <cstdint>
#include <span>

#include "engine/base/handles.hpp"
#include "engine/card/parts.hpp"
#include "engine/platform/painter.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/texture.hpp"

namespace engine {

struct KeptTextures {
    CardTexture texture;
    std::uint32_t layers = 0;
};

class Textures {
public:
    explicit Textures(SDL_GPUDevice* device);

    TextureHandle keep(std::span<const Image> layers);
    TextureHandle keep(std::span<const Relief> layers);
    void forget(TextureHandle textures);
    // For the next draw. TextureHandle{} and one that was given back are plain white, and as a relief level.
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures) const;
    void bind_relief(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle reliefs) const;
    std::uint32_t layers(TextureHandle textures) const;  // how many it has; 1 for the plain white

private:
    using Kept = KeptTextures;
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures, const Kept& otherwise) const;

    SDL_GPUDevice* device_;
    CardSampler sampler_;
    Kept white_, level_;
    Handles<TextureHandle, Kept> kept_;
};

}  // namespace engine
