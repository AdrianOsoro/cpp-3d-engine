// Lines in the world: round the cell that the player looks at, and those that a developer wants to see.
#include <algorithm>
#include <bit>
#include <cstring>

#include "engine/base/profiler.hpp"
#include "engine/card/view_state.hpp"

namespace engine {

void CardPainter::Parts::draw_outline(const ViewState& view, SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Camera& camera) {
    const Vec3 low = view.framed->low - camera.eye, high = view.framed->high - camera.eye;
    const float strip = std::max(1.0F, static_cast<float>(view.scene.height) / 540);  // pixels
    const std::array<float, 8> box{low.x, low.y, low.z, strip / static_cast<float>(view.scene.width), high.x, high.y, high.z, strip / static_cast<float>(view.scene.height)};
    SDL_PushGPUVertexUniformData(buffer, 1, box.data(), sizeof(box));
    SDL_BindGPUGraphicsPipeline(pass, programs.lines.get());
    SDL_DrawGPUPrimitives(pass, 12 * 6, 1, 0, 0);
}

// Two ends for each line. The eye is taken away here and not on the card: these are doubles, and only the small rest becomes floats,
// so a line does not shake 200 km from the middle of the world.
void CardPainter::Parts::fill_debug(ViewState& view, const Camera& camera) {
    view.line_ends.clear();
    for (const bool through_walls : {false, true}) {
        for (const DebugLine& line : view.debug_list) {
            if (line.through_walls == through_walls) {
                view.line_ends.push_back({line.from - camera.eye, line.colour});
                view.line_ends.push_back({line.to - camera.eye, line.colour});
            }
        }
        if (!through_walls) {
            view.hidden_ends = view.line_ends.size();
        }
    }
}

void CardPainter::Parts::send_debug(ViewState& view, SDL_GPUCommandBuffer* buffer) {
    if (view.line_ends.empty()) {
        return;
    }
    const Timed timed("send debug lines");
    const auto bytes = static_cast<std::uint32_t>(view.line_ends.size() * sizeof(LineEnd));
    if (view.line_ends.size() > view.line_room) {
        const std::size_t room = std::bit_ceil(std::max<std::size_t>(view.line_ends.size(), 1024));
        const auto room_bytes = static_cast<std::uint32_t>(room * sizeof(LineEnd));
        view.line_room = 0;  // until there are both: the card may refuse one, and the next picture must not count on it
        view.line_buffer = make_buffer(device, "debug lines", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, room_bytes);
        view.line_way = make_transfer(device, "debug lines on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, room_bytes);
        view.line_room = room;
    }
    // `true`: other memory, should the card still be fetching the lines of the last picture.
    std::memcpy(check(SDL_MapGPUTransferBuffer(device, view.line_way.get(), true), "the way to the graphics card"), view.line_ends.data(), bytes);
    SDL_UnmapGPUTransferBuffer(device, view.line_way.get());
    const CopyPass pass(buffer, "send debug lines");
    const SDL_GPUTransferBufferLocation from{view.line_way.get(), 0};
    const SDL_GPUBufferRegion to{view.line_buffer.get(), 0, bytes};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
}

void CardPainter::Parts::draw_debug(const ViewState& view, SDL_GPURenderPass* pass) {
    const Timed timed("draw debug lines");
    const auto run = [&](const CardPipeline& pipeline, std::size_t from, std::size_t to) {  // ends, not lines
        if (from == to) {
            return;
        }
        SDL_BindGPUGraphicsPipeline(pass, pipeline.get());
        SDL_GPUBuffer* const read = view.line_buffer.get();
        SDL_BindGPUVertexStorageBuffers(pass, 0, &read, 1);
        SDL_DrawGPUPrimitives(pass, static_cast<std::uint32_t>(to - from), 1, static_cast<std::uint32_t>(from), 0);
    };
    run(programs.debug, 0, view.hidden_ends);
    run(programs.debug_through, view.hidden_ends, view.line_ends.size());
}

}  // namespace engine
