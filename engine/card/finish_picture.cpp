// From the light of the world to the colours of the screen: smoothing, glow, the eye, enlarging, and what lies on top.
#include <algorithm>
#include <bit>
#include <cstring>
#include "engine/card/view_state.hpp"

namespace engine {

namespace {

constexpr float kGlow = 0.05F;  // how much of the light goes astray, see glow.hpp

}  // namespace

void CardPainter::Parts::finish_picture(ViewState& view, SDL_GPUCommandBuffer* buffer, const Camera& camera, SDL_GPUTexture* lit) {
    // Enlarging comes after the light has become screen colours, which is what its methods are made for, and before the letters.
    if (view.smoother) {
        if (!view.smoother->rests()) {
            view.puffs.draw_after(buffer, *this, view, camera.eye, lit);  // after the soft shade, which has nothing to do with smoke
        }
        lit = view.smoother->run(buffer, *smooth_programs, lit, view.depth.get(), view.moved.get());
    }
    view.glow.shrink(buffer, *glow_programs, lit, mixing);
    const bool adapts = view.eye.used() && view.glow.small() != nullptr;
    if (adapts) {
        view.eye.run(buffer, *eye_program, view.glow.small(), day.exposure, nearest, mixing);
    }
    view.glow.spread(buffer, *glow_programs, mixing);
    const std::array<float, 4> brightness{film ? day.exposure : -day.exposure, view.glow.picture() != nullptr ? kGlow : 0, adapts ? 1.0F : 0.0F, view.small && view.how == Enlarge::fsr1 ? 0.0F : 1.0F};
    SDL_PushGPUFragmentUniformData(buffer, 0, brightness.data(), sizeof(brightness));
    {
        SDL_GPUColorTargetInfo target{};
        target.texture = view.small ? view.small.get() : view.picture.get();
        target.load_op = SDL_GPU_LOADOP_DONT_CARE;
        target.store_op = SDL_GPU_STOREOP_STORE;
        target.cycle = false;
        const RenderPass colours(buffer, "light to colours", target);
        SDL_BindGPUGraphicsPipeline(colours.get(), view.small ? finish_small.get() : finish.get());
        const std::array<SDL_GPUTextureSamplerBinding, 3> read{{{lit, nearest.get()}, {view.glow.picture() != nullptr ? view.glow.picture() : cloud_map.get(), mixing.get()}, {adapts ? view.eye.picture() : cloud_map.get(), nearest.get()}}};
        SDL_BindGPUFragmentSamplers(colours.get(), 0, read.data(), 3);
        SDL_DrawGPUPrimitives(colours.get(), 3, 1, 0, 0);
    }
    if (view.small) {
        view.enlarger->run(buffer, view.small.get(), view.picture.get());
    }
    SDL_GPUColorTargetInfo target{};
    target.texture = view.picture.get();
    target.load_op = SDL_GPU_LOADOP_LOAD;
    target.store_op = SDL_GPU_STOREOP_STORE;
    if (!view.flat.empty()) {
        draw_flat(view, buffer, target);
    }
    if (view.overlay != nullptr && view.overlay->wanted()) {
        view.overlay->send(buffer);
        const RenderPass tools(buffer, "developers' tools", target);
        view.overlay->draw(buffer, tools.get());
    }
}

void CardPainter::Parts::send_flat(ViewState& view, SDL_GPUCommandBuffer* buffer) {
    if (!view.flat_changed || view.flat.empty()) {
        return;
    }
    const auto bytes = static_cast<std::uint32_t>(view.flat.size() * sizeof(FlatBox));
    if (view.flat.size() > view.flat_room) {
        const std::size_t larger = std::bit_ceil(std::max<std::size_t>(view.flat.size(), 1024));
        view.flat_buffer = make_buffer(device, "flat boxes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, static_cast<std::uint32_t>(larger * sizeof(FlatBox)));
        view.flat_room = larger;
    }
    const CardTransfer way = make_transfer(device, "flat boxes on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
    std::memcpy(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"), view.flat.data(), bytes);
    SDL_UnmapGPUTransferBuffer(device, way.get());
    const CopyPass pass(buffer, "send flat boxes");
    const SDL_GPUTransferBufferLocation from{way.get(), 0};
    const SDL_GPUBufferRegion to{view.flat_buffer.get(), 0, bytes};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
    view.flat_changed = false;
}

void CardPainter::Parts::draw_flat(const ViewState& view, SDL_GPUCommandBuffer* buffer, const SDL_GPUColorTargetInfo& target) {
    const RenderPass on_top(buffer, "menu and letters", target);
    SDL_GPURenderPass* const pass = on_top.get();
    SDL_BindGPUGraphicsPipeline(pass, flat_boxes.get());
    const std::array<float, 4> size{static_cast<float>(view.width), static_cast<float>(view.height), 0, 0};
    SDL_PushGPUVertexUniformData(buffer, 0, size.data(), sizeof(size));
    SDL_GPUBuffer* const read = view.flat_buffer.get();
    SDL_BindGPUVertexStorageBuffers(pass, 0, &read, 1);
    SDL_DrawGPUPrimitives(pass, 6, static_cast<Uint32>(view.flat.size()), 0, 0);
}

}  // namespace engine
