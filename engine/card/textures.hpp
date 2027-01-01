// Pictures for surfaces, on the graphics card. Those of one size lie in one array, each in a layer of its own, so that they never mix.
#pragma once

#include <cstdint>
#include <span>

#include "engine/base/handles.hpp"
#include "engine/card/parts.hpp"
#include "engine/platform/painter.hpp"
#include "engine/view/number_image.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/texture.hpp"

namespace engine {

struct KeptTextures {
    enum class Kind : std::uint8_t { colours, relief, shares, normals };
    CardTexture texture;
    std::uint32_t layers = 0;
    Kind kind = Kind::colours;
    std::uint64_t changes = 0;
};

class Textures {
public:
    explicit Textures(SDL_GPUDevice* device);

    TextureHandle keep(std::span<const Image> layers);
    TextureHandle keep(std::span<const Relief> layers);
    TextureHandle keep(const NumberImage& numbers);
    void forget(TextureHandle textures);
    // Others in their place from the next picture on, of any size. False, and nothing happens, if there are none of this kind: colours stay colours, and so on.
    bool change(TextureHandle textures, std::span<const Image> to);
    bool change(TextureHandle textures, std::span<const Relief> to);
    bool change(TextureHandle textures, const NumberImage& to);
    const KeptTextures* find(TextureHandle textures) const { return kept_.find(textures); }
    // For the next draw. TextureHandle{} and one that was given back are plain white, and as a relief level.
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures) const;
    void bind_relief(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle reliefs) const;
    std::uint32_t layers(TextureHandle textures) const;  // how many it has; 1 for the plain white

private:
    using Kept = KeptTextures;
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures, const Kept& otherwise) const;
    template <typename Kind>
    bool change_to(TextureHandle textures, std::span<const Kind> to);

    SDL_GPUDevice* device_;
    CardSampler sampler_;
    Kept white_, level_;
    Handles<TextureHandle, Kept> kept_;
};

}  // namespace engine
