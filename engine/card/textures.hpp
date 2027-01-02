// Pictures for surfaces, on the graphics card. Those of one size lie in one array, each in a layer of its own, so that they never mix.
#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/base/jobs.hpp"
#include "engine/card/parts.hpp"
#include "engine/platform/painter.hpp"
#include "engine/view/number_image.hpp"
#include "engine/view/packed_texture.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/surface_maps.hpp"
#include "engine/view/texture.hpp"

namespace engine {

struct KeptTextures {
    using Kind = PictureKind;
    CardTexture texture;
    std::uint32_t layers = 0;
    Kind kind = Kind::colours;
    std::size_t bytes = 0;  // on the card, all sizes together
    std::uint64_t changes = 0;
};

// What a material with SurfaceMaps wears: its five pictures in the order of SurfaceMaps, and how each goes on beyond its edges.
struct MapPictures {
    std::array<TextureHandle, 5> pictures{};
    std::array<std::uint8_t, 5> edges{};  // see Textures::edges()
    bool both_sides = false;
    bool fades = false;  // it is mixed with what lies behind, and is no glass: then it throws a shadow
    friend auto operator<=>(const MapPictures&, const MapPictures&) = default;
};

class Textures {
public:
    explicit Textures(SDL_GPUDevice* device);

    TextureHandle keep(std::span<const Image> layers);
    TextureHandle keep(std::span<const Relief> layers);
    TextureHandle keep(const NumberImage& numbers);
    // As it is, if the card reads such blocks, and otherwise with four bytes for each point. A relief always so: its light is worked out from four numbers, which are two layers here.
    TextureHandle keep(const PackedTexture& packed);
    void loaded() { unpacks_.reset(); }  // what came together is here: the threads that unpacked it may go
    void take_packed(bool wanted) { packed_ = wanted; }  // false: from now on as if the card could not. To compare the two
    // The same, with the smaller ones of each layer made already, see with_smaller_ones().
    TextureHandle keep(std::span<const std::vector<Image>> layers);
    TextureHandle keep(std::span<const std::vector<Relief>> layers);
    void forget(TextureHandle textures);
    // Others in their place from the next picture on, of any size. False, and nothing happens, if there are none of this kind: colours stay colours, and so on.
    bool change(TextureHandle textures, std::span<const Image> to);
    bool change(TextureHandle textures, std::span<const Relief> to);
    bool change(TextureHandle textures, const NumberImage& to);
    bool change(TextureHandle textures, const PackedTexture& to);
    std::size_t bytes() const { return bytes_; }  // on the card, of all that are kept
    const KeptTextures* find(TextureHandle textures) const { return kept_.find(textures); }
    // For the next draw. TextureHandle{} and one that was given back are plain white, and as a relief level.
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures) const;
    void bind_relief(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle reliefs) const;
    // All five: colour and normals at 8 and 9, where others have their colour and relief, and the rest from `others_at` on. One that is not there is white or
    // level, and the material says what that means.
    void bind(SDL_GPURenderPass* pass, const MapPictures& worn, std::uint32_t others_at) const;
    void bind_colour(SDL_GPURenderPass* pass, std::uint32_t slot, const MapPictures& worn) const;  // that alone, for holes
    static constexpr std::uint8_t edges(PictureEdge across, PictureEdge down) { return static_cast<std::uint8_t>(static_cast<unsigned>(across) * kEdges + static_cast<unsigned>(down)); }
    std::uint32_t layers(TextureHandle textures) const;  // how many it has; 1 for the plain white

private:
    using Kept = KeptTextures;
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures, const Kept& otherwise) const;
    SDL_GPUTextureSamplerBinding read(const MapPictures& worn, std::size_t picture) const;
    TextureHandle add(Kept&& made);
    bool change_to(TextureHandle textures, PictureKind kind, const auto& send);
    Kept sent_packed(const PackedTexture& packed);
    std::unique_ptr<Jobs> unpacks_;  // from the first picture that the card cannot read packed to the next picture that is drawn: a model brings many, and threads for each of them anew would cost more than they win

    SDL_GPUDevice* device_;
    static constexpr std::size_t kEdges = 3;  // PictureEdge
    std::array<CardSampler, kEdges * kEdges> samplers_;  // the first repeats both ways
    Kept white_, level_;
    Handles<TextureHandle, Kept> kept_;
    bool packed_ = true;
    std::size_t bytes_ = 0;
};

}  // namespace engine
