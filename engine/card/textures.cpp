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

const std::vector<std::uint8_t>& bytes_of(const Image& image) { return image.rgba; }
const std::vector<std::uint8_t>& bytes_of(const Relief& relief) { return relief.points; }
const std::vector<std::uint8_t>& bytes_of(const NumberImage& image) { return image.rgba; }

// Colours are turned into light by the card, before it mixes them; all other numbers stay as they are.
constexpr SDL_GPUTextureFormat format_of(const Image&) { return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB; }
constexpr SDL_GPUTextureFormat format_of(const Relief&) { return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; }
constexpr SDL_GPUTextureFormat format_of(const NumberImage&) { return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; }
constexpr KeptTextures::Kind kind_of(const Image&) { return KeptTextures::Kind::colours; }
constexpr KeptTextures::Kind kind_of(const Relief&) { return KeptTextures::Kind::relief; }
constexpr KeptTextures::Kind kind_of(const NumberImage& image) { return image.kind == NumberImage::Kind::normals ? KeptTextures::Kind::normals : KeptTextures::Kind::shares; }

// `all`: of each layer all its levels, as with_smaller_ones() gives them.
template <typename Kind>
KeptTextures sent(SDL_GPUDevice* device, std::span<const std::vector<Kind>> all) {
    if (all.empty() || all[0].empty()) {
        throw std::invalid_argument("textures without a picture");
    }
    const Kind& largest = all[0][0];
    std::size_t bytes = 0;
    for (const std::vector<Kind>& levels : all) {
        if (levels.size() != all[0].size() || levels[0].width != largest.width || levels[0].height != largest.height) {
            throw std::invalid_argument("the pictures of one array have different sizes");
        }
        for (const Kind& level : levels) {
            must_fit(level);
            bytes += bytes_of(level).size();
        }
    }
    if (bytes > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("the pictures of one array are too many for one way to the graphics card");
    }
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    info.format = format_of(largest);
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<std::uint32_t>(largest.width);
    info.height = static_cast<std::uint32_t>(largest.height);
    info.layer_count_or_depth = static_cast<std::uint32_t>(all.size());
    info.num_levels = static_cast<std::uint32_t>(all[0].size());
    KeptTextures out{make_texture(device, "pictures on surfaces", info), info.layer_count_or_depth, kind_of(largest)};

    const CardTransfer way = make_transfer(device, "pictures on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(bytes));
    auto* to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"));
    for (const std::vector<Kind>& levels : all) {
        for (const Kind& level : levels) {
            std::memcpy(to, bytes_of(level).data(), bytes_of(level).size());
            to += bytes_of(level).size();
        }
    }
    SDL_UnmapGPUTransferBuffer(device, way.get());
    Commands commands(device);
    {
        const CopyPass pass(commands.get(), "send pictures");
        std::uint32_t from = 0;
        for (std::uint32_t layer = 0; layer < all.size(); ++layer) {
            for (std::uint32_t level = 0; level < all[layer].size(); ++level) {
                const Kind& image = all[layer][level];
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
                from += static_cast<std::uint32_t>(bytes_of(image).size());
            }
        }
    }
    commands.hand_in("sending pictures");
    return out;
}

template <typename Kind>
KeptTextures sent(SDL_GPUDevice* device, std::span<const Kind> layers) {
    std::vector<std::vector<Kind>> all;
    for (const Kind& layer : layers) {
        if (layer.width != layers[0].width || layer.height != layers[0].height) {
            throw std::invalid_argument("the pictures of one array have different sizes");  // before any work is done
        }
        all.push_back(with_smaller_ones(layer));
    }
    return sent(device, std::span<const std::vector<Kind>>(all));
}

}  // namespace

Textures::Textures(SDL_GPUDevice* device) : device_(device) {
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.enable_anisotropy = true;
    info.max_anisotropy = kSlanted;
    info.max_lod = 32;  // all of them
    constexpr std::array<SDL_GPUSamplerAddressMode, kEdges> kBeyond{SDL_GPU_SAMPLERADDRESSMODE_REPEAT, SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT, SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE};  // in the order of PictureEdge
    for (std::size_t i = 0; i < samplers_.size(); ++i) {
        info.address_mode_u = kBeyond[i / kEdges], info.address_mode_v = kBeyond[i % kEdges];
        samplers_[i] = make_sampler(device, "pictures on surfaces", info);
    }
    const Image white{1, 1, {255, 255, 255, 255}};
    white_ = sent(device_, std::span(&white, 1));
    const Relief level{1, 1, {128, 128, 0, 255}};
    level_ = sent(device_, std::span(&level, 1));
}

TextureHandle Textures::keep(std::span<const Image> layers) { return kept_.add(sent(device_, layers)); }
TextureHandle Textures::keep(std::span<const Relief> layers) { return kept_.add(sent(device_, layers)); }
TextureHandle Textures::keep(std::span<const std::vector<Image>> layers) { return kept_.add(sent(device_, layers)); }
TextureHandle Textures::keep(std::span<const std::vector<Relief>> layers) { return kept_.add(sent(device_, layers)); }
TextureHandle Textures::keep(const NumberImage& numbers) { return kept_.add(sent(device_, std::span(&numbers, 1))); }

// As with shapes, SDL keeps the memory until the last picture that uses it is finished.
void Textures::forget(TextureHandle textures) { ENGINE_SHOULD(kept_.remove(textures)); }

template <typename Kind>
bool Textures::change_to(TextureHandle textures, std::span<const Kind> to) {
    Kept* const kept = kept_.find(textures);
    if (kept == nullptr || to.empty() || kept->kind != kind_of(to[0])) {
        return false;
    }
    Kept made = sent(device_, to);
    made.changes = kept->changes + 1;
    *kept = std::move(made);
    return true;
}
bool Textures::change(TextureHandle textures, std::span<const Image> to) { return change_to(textures, to); }
bool Textures::change(TextureHandle textures, std::span<const Relief> to) { return change_to(textures, to); }
bool Textures::change(TextureHandle textures, const NumberImage& to) { return change_to(textures, std::span(&to, 1)); }

void Textures::bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures, const Kept& otherwise) const {
    const Kept* const kept = textures == TextureHandle{} ? &otherwise : kept_.find(textures);
    const SDL_GPUTextureSamplerBinding read{(ENGINE_SHOULD(kept != nullptr) ? kept : &otherwise)->texture.get(), samplers_[0].get()};
    SDL_BindGPUFragmentSamplers(pass, slot, &read, 1);
}
void Textures::bind(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle textures) const { bind(pass, slot, textures, white_); }
void Textures::bind_relief(SDL_GPURenderPass* pass, std::uint32_t slot, TextureHandle reliefs) const { bind(pass, slot, reliefs, level_); }

SDL_GPUTextureSamplerBinding Textures::read(const MapPictures& worn, std::size_t picture) const {
    const Kept* const kept = kept_.find(worn.pictures[picture]);
    return {(kept != nullptr ? kept : picture == 1 ? &level_ : &white_)->texture.get(), samplers_[worn.edges[picture]].get()};
}
void Textures::bind(SDL_GPURenderPass* pass, const MapPictures& worn, std::uint32_t others_at) const {
    const std::array<SDL_GPUTextureSamplerBinding, 5> all{read(worn, 0), read(worn, 1), read(worn, 2), read(worn, 3), read(worn, 4)};
    SDL_BindGPUFragmentSamplers(pass, 8, all.data(), 2);
    SDL_BindGPUFragmentSamplers(pass, others_at, all.data() + 2, 3);
}
void Textures::bind_colour(SDL_GPURenderPass* pass, std::uint32_t slot, const MapPictures& worn) const {
    const SDL_GPUTextureSamplerBinding colour = read(worn, 0);
    SDL_BindGPUFragmentSamplers(pass, slot, &colour, 1);
}

std::uint32_t Textures::layers(TextureHandle textures) const {
    const Kept* const kept = kept_.find(textures);
    return kept != nullptr ? kept->layers : 1;
}

}  // namespace engine
