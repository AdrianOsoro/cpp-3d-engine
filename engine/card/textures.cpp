#include "engine/card/textures.hpp"

#include <cstddef>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

#include "engine/base/must.hpp"
#include "engine/card/named.hpp"

namespace engine {

namespace {

constexpr float kSlanted = 16;  // so many times longer than wide may be what a point of the screen covers. Most cards can do that; others take what they can

}  // namespace

Textures::Textures(SDL_GPUDevice* device) : device_(device) {
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    info.address_mode_u = info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.enable_anisotropy = true;
    info.max_anisotropy = kSlanted;
    info.max_lod = 32;  // all of them
    sampler_ = make_sampler(device, "pictures on surfaces", info);
    const Image white{1, 1, {255, 255, 255, 255}};
    white_ = sent({&white, 1});
}

Textures::Kept Textures::sent(std::span<const Image> layers) const {
    if (layers.empty()) {
        throw std::invalid_argument("textures without a picture");
    }
    std::vector<std::vector<Image>> all;
    std::size_t bytes = 0;
    for (const Image& layer : layers) {
        if (layer.width != layers[0].width || layer.height != layers[0].height) {
            throw std::invalid_argument("the pictures of one array have different sizes");
        }
        for (const Image& level : all.emplace_back(with_smaller_ones(layer))) {
            bytes += level.rgba.size();
        }
    }
    if (bytes > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("the pictures of one array are too many for one way to the graphics card");
    }
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB;  // the card turns it into light before it mixes
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<std::uint32_t>(layers[0].width);
    info.height = static_cast<std::uint32_t>(layers[0].height);
    info.layer_count_or_depth = static_cast<std::uint32_t>(layers.size());
    info.num_levels = static_cast<std::uint32_t>(all[0].size());
    Kept out{make_texture(device_, "pictures on surfaces", info), info.layer_count_or_depth};

    const CardTransfer way = make_transfer(device_, "pictures on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(bytes));
    auto* to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device_, way.get(), false), "the way to the graphics card"));
    for (const std::vector<Image>& levels : all) {
        for (const Image& level : levels) {
            std::memcpy(to, level.rgba.data(), level.rgba.size());
            to += level.rgba.size();
        }
    }
    SDL_UnmapGPUTransferBuffer(device_, way.get());
    Commands commands(device_);
    {
        const CopyPass pass(commands.get(), "send pictures");
        std::uint32_t from = 0;
        for (std::uint32_t layer = 0; layer < all.size(); ++layer) {
            for (std::uint32_t level = 0; level < all[layer].size(); ++level) {
                const Image& image = all[layer][level];
                SDL_GPUTextureTransferInfo source{};
                source.transfer_buffer = way.get();
                source.offset = from;
                SDL_GPUTextureRegion region{};
                region.texture = out.texture.get();
                region.mip_level = level;
                region.layer = layer;
                region.w = static_cast<std::uint32_t>(image.width);
                region.h = static_cast<std::uint32_t>(image.height);
                region.d = 1;
                SDL_UploadToGPUTexture(pass.get(), &source, &region, false);
                from += static_cast<std::uint32_t>(image.rgba.size());
            }
        }
    }
    commands.hand_in("sending pictures");
    return out;
}

TextureHandle Textures::keep(std::span<const Image> layers) { return kept_.add(sent(layers)); }

// As with shapes, SDL keeps the memory until the last picture that uses it is finished.
void Textures::forget(TextureHandle textures) { ENGINE_SHOULD(kept_.remove(textures)); }

void Textures::bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures) const {
    const Kept* const kept = textures == TextureHandle{} ? &white_ : kept_.find(textures);
    const SDL_GPUTextureSamplerBinding read{(ENGINE_SHOULD(kept != nullptr) ? kept : &white_)->texture.get(), sampler_.get()};
    SDL_BindGPUFragmentSamplers(pass, slot, &read, 1);
}

std::uint32_t Textures::layers(TextureHandle textures) const {
    const Kept* const kept = kept_.find(textures);
    return kept != nullptr ? kept->layers : 1;
}

}  // namespace engine
