#include "engine/card/probes.hpp"

#include <cstring>
#include <span>

#include "engine/base/profiler.hpp"
#include "engine/card/painter_parts.hpp"

namespace engine {

CardProbes::CardProbes(SDL_GPUDevice* device) : device_(device) {
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    mixing_ = make_sampler(device, "thrown light", info);
    make_picture(1, 1, 1);
}

void CardProbes::make_picture(Uint32 wide, Uint32 high, Uint32 layers) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;  // not 3D, see CardLitCells::make_picture()
    info.format = kLightFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = wide, info.height = high, info.layer_count_or_depth = layers;
    info.num_levels = 1;
    picture_ = make_texture(device_, "thrown light", info);
    size_ = {wide, high, layers};
}

void CardProbes::take(const LightProbes& light) {
    box_ = {};
    to_send_.clear();
    if (light.probes.empty()) {
        return;
    }
    const std::array<Uint32, 3> size{static_cast<Uint32>(light.box.counts.x), static_cast<Uint32>(light.box.counts.z), static_cast<Uint32>(light.box.counts.y) * kSides};
    if (size != size_) {
        way_ = make_transfer(device_, "thrown light", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(light.probes.size() * kSides * 4 * sizeof(std::float16_t)));
        make_picture(size[0], size[1], size[2]);  // last, for it notes the size: if one of the two fails, the next time tries both again
    }
    to_send_.reserve(light.probes.size() * kSides * 4);
    for (std::size_t side = 0; side < kSides; ++side) {
        for (const Probe& probe : light.probes) {
            const Vec3 bright = probe.light[side] * probe.counts;
            for (const float number : {bright.x, bright.y, bright.z, probe.counts}) {
                to_send_.push_back(static_cast<std::float16_t>(number));
            }
        }
    }
    box_ = light.box;
}

void CardProbes::send(SDL_GPUCommandBuffer* buffer) {
    if (to_send_.empty()) {
        return;
    }
    const Timed timed("thrown light");
    const auto bytes = std::as_bytes(std::span(to_send_));
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"), bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    const CopyPass pass(buffer, "send thrown light");
    for (Uint32 layer = 0; layer < size_[2]; ++layer) {
        SDL_GPUTextureTransferInfo from{};
        from.transfer_buffer = way_.get();
        from.offset = layer * size_[0] * size_[1] * 4 * static_cast<Uint32>(sizeof(std::float16_t));
        SDL_GPUTextureRegion to{};
        to.texture = picture_.get();
        to.layer = layer;
        to.w = size_[0], to.h = size_[1], to.d = 1;
        SDL_UploadToGPUTexture(pass.get(), &from, &to, false);
    }
    to_send_.clear();
}

void CardProbes::bind(SDL_GPURenderPass* pass, std::uint32_t slot) const {
    const SDL_GPUTextureSamplerBinding read{picture_.get(), mixing_.get()};
    SDL_BindGPUFragmentSamplers(pass, slot, &read, 1);
}

std::array<std::array<float, 4>, 2> CardProbes::frame(Place eye) const {
    if (box_.counts.x == 0) {
        return {};
    }
    return {four(box_.low - eye, 1 / box_.apart), std::array<float, 4>{static_cast<float>(box_.counts.x), static_cast<float>(box_.counts.y), static_cast<float>(box_.counts.z), 0}};
}

}  // namespace engine
