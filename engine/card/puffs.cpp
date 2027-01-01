#include "engine/card/puffs.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>

#include "engine/base/profiler.hpp"
#include "engine/card/view_state.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kPuffVert[] =
#include "puff.vert.inc"
    ;
constexpr std::uint32_t kPuffFrag[] =
#include "puff.frag.inc"
    ;

CardTexture send_noise(SDL_GPUDevice* device) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_3D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = info.layer_count_or_depth = kPuffNoise;
    info.num_levels = 1;
    CardTexture noise = make_texture(device, "shape of smoke", info);
    const std::vector<unsigned char> texels = puff_noise();
    const CardTransfer way = make_transfer(device, "shape of smoke on its way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(texels.size()));
    std::ranges::copy(texels, static_cast<unsigned char*>(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card")));
    SDL_UnmapGPUTransferBuffer(device, way.get());
    Commands work(device);
    {
        const CopyPass pass(work.get(), "send the shape of smoke");
        const SDL_GPUTextureTransferInfo from{way.get(), 0, 0, 0};
        SDL_GPUTextureRegion to{};
        to.texture = noise.get();
        to.w = to.h = to.d = kPuffNoise;
        SDL_UploadToGPUTexture(pass.get(), &from, &to, false);
    }
    work.hand_in("the graphics card did not take the shape of smoke");
    return noise;
}

}  // namespace

void PuffPrograms::make_ready(SDL_GPUDevice* device, SDL_GPUSampleCount samples, bool over_time) {
    if (!noise) {
        SDL_GPUSamplerCreateInfo info{};
        info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
        info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        repeating = make_sampler(device, "shape of smoke", info);
        noise = send_noise(device);
    }
    if (pipeline && samples == made_for && over_time == made_over_time) {
        return;
    }
    const CardShader vertex = make_shader(device, "smoke", kPuffVert, SDL_GPU_SHADERSTAGE_VERTEX, {.samplers = 2, .buffers = 1, .uniforms = 3});
    const CardShader fragment = make_shader(device, "smoke", kPuffFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 3, .buffers = 1, .uniforms = 2});
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex.get();
    info.fragment_shader = fragment.get();
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.enable_depth_clip = true;
    SDL_GPUColorTargetDescription target{};
    target.format = kLightFormat;
    target.blend_state.enable_blend = true;  // its light is added to what it lets through. The fourth number belongs to the scene
    target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.color_blend_op = target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    if (!over_time) {
        info.multisample_state.sample_count = samples;
        info.target_info.has_depth_stencil_target = true;
        info.target_info.depth_stencil_format = kDepthFormat;
        info.depth_stencil_state.enable_depth_test = true;
        info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER;
    }
    pipeline = make_pipeline(device, "smoke", info);
    made_for = samples;
    made_over_time = over_time;
}

void Puffs::send(SDL_GPUCommandBuffer* buffer, PuffPrograms& programs, const Camera& camera, SDL_GPUSampleCount samples, bool over_time) {
    seen_.clear();
    order_.clear();
    for (std::uint32_t i = 0; i < given_.size(); ++i) {
        const Puff& puff = given_[i];
        const Vec3 at = puff.at - camera.eye;
        const float round = puff.size + std::sqrt(dot(puff.along, puff.along));
        const Vec3 half{round, round, round};
        if (puff.thick > 0 && puff.size > 0 && dot(at, camera.forward) + round > camera.nearest && camera.sees(at - half, at + half)) {
            order_.emplace_back(dot(at, at), i);
        }
    }
    if (order_.empty()) {
        return;
    }
    const Timed timed("smoke");
    programs.make_ready(device_, samples, over_time);
    std::ranges::sort(order_, std::greater{});
    for (const auto& [far, i] : order_) {
        const Puff& puff = given_[i];
        seen_.push_back({four(puff.at - camera.eye, puff.size), four(puff.along, puff.thick), four(puff.colour, puff.kelvin), {puff.ragged, puff.seed, puff.changed, 0}});
    }
    const std::size_t bytes = seen_.size() * sizeof(OnCard);
    if (seen_.size() > room_) {
        const std::size_t more = std::bit_ceil(std::max<std::size_t>(seen_.size(), 256));
        room_ = 0;  // until there are both: the card may refuse one, and the next picture must not count on it
        buffer_ = make_buffer(device_, "smoke", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, static_cast<std::uint32_t>(more * sizeof(OnCard)));
        way_ = make_transfer(device_, "smoke on its way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(more * sizeof(OnCard)));
        room_ = more;
    }
    std::ranges::copy(seen_, static_cast<OnCard*>(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card")));
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    const CopyPass pass(buffer, "send smoke");
    const SDL_GPUTransferBufferLocation from{way_.get(), 0};
    const SDL_GPUBufferRegion to{buffer_.get(), 0, static_cast<std::uint32_t>(bytes)};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
}

std::uint64_t Puffs::content() const { return seen_.empty() ? 0 : mixed_bytes(seen_.size(), std::as_bytes(std::span(seen_))); }

void Puffs::draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const CardPainter::Parts& parts, const CardPainter::ViewState& view, Place eye, SDL_GPUTexture* depths) const {
    const std::array<float, 4> how{depths != nullptr ? 1.0F : 0.0F, 1.2F * straight_.right[3] / static_cast<float>(view.scene.width), 0, 0};  // y: a little more than half a pixel, one metre away
    SDL_PushGPUVertexUniformData(buffer, 0, &leaning_, sizeof(leaning_));
    SDL_PushGPUVertexUniformData(buffer, 2, how.data(), sizeof(how));
    SDL_PushGPUFragmentUniformData(buffer, 0, &straight_, sizeof(straight_));
    SDL_PushGPUFragmentUniformData(buffer, 1, how.data(), sizeof(how));
    SDL_BindGPUGraphicsPipeline(pass, parts.puff_programs->pipeline.get());
    view.shadows.tell_corners_where(buffer, eye);
    view.shadows.bind_for_corners(pass);
    const std::array<SDL_GPUTextureSamplerBinding, 3> read_by_pixels{{{parts.sky_table.get(), parts.mixing.get()}, {depths != nullptr ? depths : parts.sky_table.get(), parts.nearest.get()}, {parts.puff_programs->noise.get(), parts.puff_programs->repeating.get()}}};
    SDL_BindGPUFragmentSamplers(pass, 0, read_by_pixels.data(), read_by_pixels.size());
    SDL_GPUBuffer* const read = buffer_.get();
    SDL_BindGPUVertexStorageBuffers(pass, 0, &read, 1);
    SDL_BindGPUFragmentStorageBuffers(pass, 0, &read, 1);
    SDL_DrawGPUPrimitives(pass, 6, static_cast<Uint32>(seen_.size()), 0, 0);
}

void Puffs::draw_in_scene(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const CardPainter::Parts& parts, const CardPainter::ViewState& view, Place eye) const {
    if (!seen_.empty()) {
        const NamedWork work(buffer, "smoke");
        draw(buffer, pass, parts, view, eye, nullptr);
    }
}

void Puffs::draw_after(SDL_GPUCommandBuffer* buffer, const CardPainter::Parts& parts, const CardPainter::ViewState& view, Place eye, SDL_GPUTexture* light) const {
    if (seen_.empty()) {
        return;
    }
    SDL_GPUColorTargetInfo target{};
    target.texture = light;
    target.load_op = SDL_GPU_LOADOP_LOAD;
    target.store_op = SDL_GPU_STOREOP_STORE;
    const RenderPass pass(buffer, "smoke", target);
    draw(buffer, pass.get(), parts, view, eye, view.depth.get());
}

}  // namespace engine
