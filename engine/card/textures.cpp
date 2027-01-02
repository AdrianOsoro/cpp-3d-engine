#include "engine/card/textures.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <limits>
#include <numeric>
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
constexpr SDL_GPUTextureFormat plain_format(PictureKind kind) { return kind == PictureKind::colours ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; }
SDL_GPUTextureFormat packed_format(PictureKind kind, Packing packing) {
    switch (packing) {
        case Packing::colours: return kind == PictureKind::colours ? SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM;
        case Packing::two_numbers: return SDL_GPU_TEXTUREFORMAT_BC5_RG_UNORM;
        case Packing::one_number: return SDL_GPU_TEXTUREFORMAT_BC4_R_UNORM;
    }
    return SDL_GPU_TEXTUREFORMAT_INVALID;
}
constexpr PictureKind kind_of(const Image&) { return PictureKind::colours; }
constexpr PictureKind kind_of(const Relief&) { return PictureKind::relief; }
constexpr PictureKind kind_of(const NumberImage& image) { return image.kind == NumberImage::Kind::normals ? PictureKind::normals : PictureKind::shares; }

struct Size {  // one picture of one size, as its bytes go to the card
    int width = 0, height = 0;
    std::span<const std::uint8_t> bytes;
};
using Layers = std::vector<std::vector<Size>>;  // all with the same sizes, from the largest down

KeptTextures sent(SDL_GPUDevice* device, const Layers& layers, PictureKind kind, SDL_GPUTextureFormat format) {
    std::size_t bytes = 0;
    for (const std::vector<Size>& sizes : layers) {
        bytes = std::accumulate(sizes.begin(), sizes.end(), bytes, [](std::size_t sum, const Size& one) { return sum + one.bytes.size(); });
    }
    if (bytes > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("the pictures of one array are too many for one way to the graphics card");
    }
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    info.format = format;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<std::uint32_t>(layers[0][0].width);
    info.height = static_cast<std::uint32_t>(layers[0][0].height);
    info.layer_count_or_depth = static_cast<std::uint32_t>(layers.size());
    info.num_levels = static_cast<std::uint32_t>(layers[0].size());
    KeptTextures out{.texture = make_texture(device, "pictures on surfaces", info), .layers = info.layer_count_or_depth, .kind = kind, .bytes = bytes};

    const CardTransfer way = make_transfer(device, "pictures on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(bytes));
    auto* to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"));
    for (const std::vector<Size>& sizes : layers) {
        for (const Size& one : sizes) {
            std::memcpy(to, one.bytes.data(), one.bytes.size());
            to += one.bytes.size();
        }
    }
    SDL_UnmapGPUTransferBuffer(device, way.get());
    Commands commands(device);
    {
        const CopyPass pass(commands.get(), "send pictures");
        std::uint32_t from = 0;
        for (std::uint32_t layer = 0; layer < layers.size(); ++layer) {
            for (std::uint32_t level = 0; level < layers[layer].size(); ++level) {
                const Size& one = layers[layer][level];
                SDL_GPUTextureTransferInfo source{};
                source.transfer_buffer = way.get();
                source.offset = from;
                SDL_GPUTextureRegion region{};
                region.texture = out.texture.get();
                region.mip_level = level;
                region.layer = layer;
                region.w = static_cast<std::uint32_t>(one.width);
                region.h = static_cast<std::uint32_t>(one.height);
                region.d = 1;
                SDL_UploadToGPUTexture(pass.get(), &source, &region, false);
                from += static_cast<std::uint32_t>(one.bytes.size());
            }
        }
    }
    commands.hand_in("sending pictures");
    return out;
}

// `all`: of each layer all its levels, as with_smaller_ones() gives them.
template <typename Kind>
KeptTextures sent(SDL_GPUDevice* device, std::span<const std::vector<Kind>> all) {
    if (all.empty() || all[0].empty()) {
        throw std::invalid_argument("textures without a picture");
    }
    const Kind& largest = all[0][0];
    Layers to;
    for (const std::vector<Kind>& levels : all) {
        if (levels.size() != all[0].size() || levels[0].width != largest.width || levels[0].height != largest.height) {
            throw std::invalid_argument("the pictures of one array have different sizes");
        }
        std::vector<Size>& sizes = to.emplace_back();
        for (const Kind& level : levels) {
            must_fit(level);
            sizes.push_back({level.width, level.height, bytes_of(level)});
        }
    }
    return sent(device, to, kind_of(largest), plain_format(kind_of(largest)));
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

KeptTextures Textures::sent_packed(const PackedTexture& packed) {
    must_fit(packed);
    Layers to;
    const SDL_GPUTextureFormat format = packed_format(packed.kind, packed.layers[0].packing);
    if (packed_ && packed.kind != PictureKind::relief && SDL_GPUTextureSupportsFormat(device_, format, SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
        for (const PackedPicture& layer : packed.layers) {
            std::vector<Size>& sizes = to.emplace_back();
            std::ranges::transform(layer.sizes, std::back_inserter(sizes), [](const PackedSize& one) { return Size{one.width, one.height, one.blocks}; });
        }
        return sent(device_, to, packed.kind, format);
    }
    if (!unpacks_) {
        unpacks_ = std::make_unique<Jobs>();
    }
    const std::vector<Image> plain = unpacked_sizes(packed, *unpacks_);
    std::ranges::transform(plain, std::back_inserter(to.emplace_back()), [](const Image& one) { return Size{one.width, one.height, one.rgba}; });
    return sent(device_, to, packed.kind, plain_format(packed.kind));
}

TextureHandle Textures::add(Kept&& made) {
    const std::size_t bytes = made.bytes;
    const TextureHandle out = kept_.add(std::move(made));
    bytes_ += bytes;
    return out;
}
TextureHandle Textures::keep(std::span<const Image> layers) { return add(sent(device_, layers)); }
TextureHandle Textures::keep(std::span<const Relief> layers) { return add(sent(device_, layers)); }
TextureHandle Textures::keep(std::span<const std::vector<Image>> layers) { return add(sent(device_, layers)); }
TextureHandle Textures::keep(std::span<const std::vector<Relief>> layers) { return add(sent(device_, layers)); }
TextureHandle Textures::keep(const NumberImage& numbers) { return add(sent(device_, std::span(&numbers, 1))); }
TextureHandle Textures::keep(const PackedTexture& packed) { return add(sent_packed(packed)); }

// As with shapes, SDL keeps the memory until the last picture that uses it is finished.
void Textures::forget(TextureHandle textures) {
    const Kept* const kept = kept_.find(textures);
    bytes_ -= kept != nullptr ? kept->bytes : 0;
    ENGINE_SHOULD(kept_.remove(textures));
}

bool Textures::change_to(TextureHandle textures, PictureKind kind, const auto& send) {
    Kept* const kept = kept_.find(textures);
    if (kept == nullptr || kept->kind != kind) {
        return false;
    }
    Kept made = send();
    made.changes = kept->changes + 1;
    bytes_ = bytes_ - kept->bytes + made.bytes;
    *kept = std::move(made);
    return true;
}
bool Textures::change(TextureHandle textures, std::span<const Image> to) {
    return !to.empty() && change_to(textures, PictureKind::colours, [&] { return sent(device_, to); });
}
bool Textures::change(TextureHandle textures, std::span<const Relief> to) {
    return !to.empty() && change_to(textures, PictureKind::relief, [&] { return sent(device_, to); });
}
bool Textures::change(TextureHandle textures, const NumberImage& to) {
    return change_to(textures, kind_of(to), [&] { return sent(device_, std::span(&to, 1)); });
}
bool Textures::change(TextureHandle textures, const PackedTexture& to) {
    return change_to(textures, to.kind, [&] { return sent_packed(to); });
}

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
