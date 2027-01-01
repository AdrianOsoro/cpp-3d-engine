#include "engine/card/surroundings.hpp"

#include "engine/base/must.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kShapeVert[] =
#include "shape.vert.inc"
    ;
constexpr std::uint32_t kAroundFrag[] =
#include "shape_around.frag.inc"
    ;
constexpr std::uint32_t kMappedVert[] =
#include "shape_mapped.vert.inc"
    ;
constexpr std::uint32_t kMappedAroundFrag[] =
#include "shape_mapped_around.frag.inc"
    ;

CardTexture make_cube(SDL_GPUDevice* device, int wide) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_CUBE;
    info.format = kLightFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = static_cast<Uint32>(wide);
    info.layer_count_or_depth = 6;
    info.num_levels = 1;
    for (int side = wide; side > 1; side /= 2) {
        ++info.num_levels;
    }
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    return make_texture(device, "surroundings", info);
}

CardPipeline make_program(SDL_GPUDevice* device, bool mapped) {
    const CardShader corners = mapped ? make_shader(device, "surroundings with maps", kMappedVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 5, .uniforms = 2}) : make_shader(device, "surroundings", kShapeVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 3, .uniforms = 2});
    const CardShader colours = mapped ? make_shader(device, "surroundings with maps", kMappedAroundFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = kPicturesOfMapped - 1, .buffers = 2, .uniforms = 2})
                                      : make_shader(device, "surroundings", kAroundFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = kPicturesOfLit - 1, .buffers = 2, .uniforms = 2});
    SDL_GPUColorTargetDescription target{};
    target.format = kLightFormat;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = corners.get();
    info.fragment_shader = colours.get();
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;  // some have holes, and then both sides are seen
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;  // a cube is looked at from within, so its sides are mirror images: see next_side()
    info.rasterizer_state.enable_depth_clip = true;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    info.target_info.has_depth_stencil_target = true;
    info.target_info.depth_stencil_format = kDepthFormat;
    info.depth_stencil_state.enable_depth_test = info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER;
    return make_pipeline(device, mapped ? "surroundings with maps" : "surroundings", info);
}

}  // namespace

Surroundings::Surroundings(SDL_GPUDevice* device) : device_(device), program_(make_program(device, false)), cube_(make_cube(device, 1)) {
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.max_lod = 16;
    mixing_ = make_sampler(device, "surroundings", info);
}

CardPipeline Surroundings::mapped_program(SDL_GPUDevice* device) { return make_program(device, true); }

void Surroundings::use(const std::optional<MirrorBox>& box) {
    if (box && !depth_) {
        CardTexture deep = make_texture(device_, "surroundings, depth", kDepthFormat, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, kWide, kWide);
        cube_ = make_cube(device_, kWide);
        depth_ = std::move(deep);
    }
    if (!(now_.complete && box && box_ && box->from == box_->from)) {
        now_ = {};
    }
    box_ = box;
}

// Which way the sides of a cube look, and where the right and the top of their pictures are, is the same for all graphics cards (Vulkan's specification,
// "Cube Map Face Selection"). Right and up are those of a mirror image.
Camera Surroundings::next_side() {
    constexpr std::array<std::array<Vec3, 3>, kSides> kWays{{{{{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}}, {{{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}}, {{{0, 1, 0}, {1, 0, 0}, {0, 0, -1}}},
                                                             {{{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}}, {{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}}}, {{{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}}}};
    ENGINE_MUST(box_.has_value());
    const std::size_t side = coming_.side = (coming_.side + 1) % kSides;
    return {.eye = box_->from, .forward = kWays[side][0], .right = kWays[side][1], .up = kWays[side][2], .half_width = 1, .half_height = 1, .nearest = 0.05F};
}

SDL_GPUColorTargetInfo Surroundings::target_of(std::size_t side) const {
    SDL_GPUColorTargetInfo target{};  // cleared to 0: nothing stands there
    target.texture = cube_.get();
    target.layer_or_depth_plane = static_cast<Uint32>(side);
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.cycle = false;  // see draw_picture()
    return target;
}

SDL_GPUDepthStencilTargetInfo Surroundings::depth_target() const {
    SDL_GPUDepthStencilTargetInfo deep{};
    deep.texture = depth_.get();
    deep.clear_depth = 0;
    deep.load_op = SDL_GPU_LOADOP_CLEAR;
    deep.store_op = SDL_GPU_STOREOP_DONT_CARE;
    deep.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    deep.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    deep.cycle = false;
    return deep;
}

void Surroundings::finish(SDL_GPUCommandBuffer* buffer) {
    SDL_GenerateMipmapsForGPUTexture(buffer, cube_.get());
    coming_.complete = true;
}

void Surroundings::bind(SDL_GPURenderPass* pass, std::uint32_t slot) const {
    const SDL_GPUTextureSamplerBinding read{cube_.get(), mixing_.get()};
    SDL_BindGPUFragmentSamplers(pass, slot, &read, 1);
}

std::array<std::array<float, 4>, 3> Surroundings::frame(Place eye) const {
    if (!box_ || !coming_.complete) {
        return {};
    }
    return {four(box_->low - eye, 1), four(box_->high - eye, 0), four(box_->from - eye, 0)};
}

}  // namespace engine
