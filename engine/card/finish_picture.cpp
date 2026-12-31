// From the light of the world to the colours of the screen: smoothing, glow, the eye, enlarging, and what lies on top.
#include <algorithm>
#include <bit>
#include <cstring>

#include "engine/card/card_eye.hpp"
#include "engine/card/glow.hpp"
#include "engine/card/occlusion.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/card/puffs.hpp"

namespace engine {

namespace {

constexpr float kGlow = 0.05F;  // how much of the light goes astray, see glow.hpp

}  // namespace

void CardPainter::Parts::finish_picture(SDL_GPUCommandBuffer* buffer, const Camera& camera) {
    // Enlarging comes after the light has become screen colours, which is what its methods are made for, and before the letters.
    SDL_GPUTexture* lit = light.get();
    if (smoother) {
        if (occlusion && !smoother->rests()) {
            lit = occlusion->run(buffer, camera, smoother->shift(), lit, depth.get(), nearest);
        }
        if (!smoother->rests()) {
            puffs->draw_after(buffer, *this, camera.eye, lit);  // after the soft shade, which has nothing to do with smoke
        }
        lit = smoother->run(buffer, lit, depth.get(), moved.get());
    }
    glow->shrink(buffer, lit, mixing);
    const bool adapts = eye->used() && glow->small() != nullptr;
    if (adapts) {
        eye->run(buffer, glow->small(), day.exposure, nearest, mixing);
    }
    glow->spread(buffer, mixing);
    const std::array<float, 4> brightness{film ? day.exposure : -day.exposure, glow->picture() != nullptr ? kGlow : 0, adapts ? 1.0F : 0.0F, small && how == Enlarge::fsr1 ? 0.0F : 1.0F};
    SDL_PushGPUFragmentUniformData(buffer, 0, brightness.data(), sizeof(brightness));
    {
        SDL_GPUColorTargetInfo target{};
        target.texture = small ? small.get() : picture.get();
        target.load_op = SDL_GPU_LOADOP_DONT_CARE;
        target.store_op = SDL_GPU_STOREOP_STORE;
        target.cycle = false;
        const RenderPass colours(buffer, "light to colours", target);
        SDL_BindGPUGraphicsPipeline(colours.get(), small ? finish_small.get() : finish.get());
        const std::array<SDL_GPUTextureSamplerBinding, 3> read{{{lit, nearest.get()}, {glow->picture() != nullptr ? glow->picture() : cloud_map.get(), mixing.get()}, {adapts ? eye->picture() : cloud_map.get(), nearest.get()}}};
        SDL_BindGPUFragmentSamplers(colours.get(), 0, read.data(), 3);
        SDL_DrawGPUPrimitives(colours.get(), 3, 1, 0, 0);
    }
    if (small) {
        enlarger->run(buffer, small.get(), picture.get());
    }
    SDL_GPUColorTargetInfo target{};
    target.texture = picture.get();
    target.load_op = SDL_GPU_LOADOP_LOAD;
    target.store_op = SDL_GPU_STOREOP_STORE;
    if (!flat.empty()) {
        draw_flat(buffer, target);
    }
    if (overlay != nullptr && overlay->wanted()) {
        overlay->send(buffer);
        const RenderPass tools(buffer, "developers' tools", target);
        overlay->draw(buffer, tools.get());
    }
}

void CardPainter::Parts::send_flat(SDL_GPUCommandBuffer* buffer) {
    if (!flat_changed || flat.empty()) {
        return;
    }
    const auto bytes = static_cast<std::uint32_t>(flat.size() * sizeof(FlatBox));
    if (flat.size() > flat_room) {
        const std::size_t larger = std::bit_ceil(std::max<std::size_t>(flat.size(), 1024));
        flat_buffer = make_buffer(device, "flat boxes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, static_cast<std::uint32_t>(larger * sizeof(FlatBox)));
        flat_room = larger;
    }
    const CardTransfer way = make_transfer(device, "flat boxes on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
    std::memcpy(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"), flat.data(), bytes);
    SDL_UnmapGPUTransferBuffer(device, way.get());
    const CopyPass pass(buffer, "send flat boxes");
    const SDL_GPUTransferBufferLocation from{way.get(), 0};
    const SDL_GPUBufferRegion to{flat_buffer.get(), 0, bytes};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
    flat_changed = false;
}

void CardPainter::Parts::draw_flat(SDL_GPUCommandBuffer* buffer, const SDL_GPUColorTargetInfo& target) {
    const RenderPass on_top(buffer, "menu and letters", target);
    SDL_GPURenderPass* const pass = on_top.get();
    SDL_BindGPUGraphicsPipeline(pass, flat_boxes.get());
    const std::array<float, 4> size{static_cast<float>(width), static_cast<float>(height), 0, 0};
    SDL_PushGPUVertexUniformData(buffer, 0, size.data(), sizeof(size));
    SDL_GPUBuffer* const read = flat_buffer.get();
    SDL_BindGPUVertexStorageBuffers(pass, 0, &read, 1);
    SDL_DrawGPUPrimitives(pass, 6, static_cast<Uint32>(flat.size()), 0, 0);
}

}  // namespace engine
