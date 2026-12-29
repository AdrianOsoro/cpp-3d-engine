// The programs on the card and the pictures they draw into.
#include <algorithm>
#include <cmath>

#include "engine/card/painter_parts.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kWorldVert[] =
#include "world.vert.inc"
    ;
constexpr std::uint32_t kSolidFrag[] =
#include "solid.frag.inc"
    ;
constexpr std::uint32_t kCutOutFrag[] =
#include "cut_out.frag.inc"
    ;
constexpr std::uint32_t kGlassFrag[] =
#include "glass.frag.inc"
    ;
constexpr std::uint32_t kWholeVert[] =
#include "whole.vert.inc"
    ;
constexpr std::uint32_t kSkyFrag[] =
#include "sky.frag.inc"
    ;
constexpr std::uint32_t kFlatVert[] =
#include "flat.vert.inc"
    ;
constexpr std::uint32_t kFlatFrag[] =
#include "flat.frag.inc"
    ;
constexpr std::uint32_t kOutlineVert[] =
#include "outline.vert.inc"
    ;
constexpr std::uint32_t kOutlineFrag[] =
#include "outline.frag.inc"
    ;
constexpr std::uint32_t kDebugVert[] =
#include "debug.vert.inc"
    ;
constexpr std::uint32_t kDebugFrag[] =
#include "debug.frag.inc"
    ;
constexpr std::uint32_t kFinishFrag[] =
#include "finish.frag.inc"
    ;

enum class Does : std::uint8_t { hides, tints, outlines, fills_rest, finishes, lies_on_top, connects };

CardPipeline pipeline(SDL_GPUDevice* device, const CardShader& vertex, const CardShader& fragment, Does what, SDL_GPUSampleCount samples) {
    SDL_GPUColorTargetDescription target{};
    target.format = what == Does::finishes || what == Does::lies_on_top ? kPictureFormat : kLightFormat;
    if (what == Does::tints || what == Does::outlines || what == Does::lies_on_top) {
        target.blend_state.enable_blend = true;
        target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.color_blend_op = target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    }
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex.get();
    info.fragment_shader = fragment.get();
    info.primitive_type = what == Does::connects ? SDL_GPU_PRIMITIVETYPE_LINELIST : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = what == Does::hides || what == Does::tints ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.rasterizer_state.enable_depth_clip = true;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    if (what != Does::finishes && what != Does::lies_on_top) {
        info.multisample_state.sample_count = samples;
        info.target_info.has_depth_stencil_target = true;
        info.target_info.depth_stencil_format = kDepthFormat;
        info.depth_stencil_state.enable_depth_test = true;
        info.depth_stencil_state.enable_depth_write = what == Does::hides;
        // The sky lies at depth 0, exactly where nothing else was drawn.
        info.depth_stencil_state.compare_op = what == Does::fills_rest ? SDL_GPU_COMPAREOP_GREATER_OR_EQUAL : SDL_GPU_COMPAREOP_GREATER;
    }
    return {check(SDL_CreateGPUGraphicsPipeline(device, &info), "a pipeline of the graphics card"), {device}};
}

}  // namespace

CardShader make_shader(SDL_GPUDevice* device, std::span<const std::uint32_t> code, SDL_GPUShaderStage stage, const ShaderReads& reads) {
    SDL_GPUShaderCreateInfo info{};
    info.code = reinterpret_cast<const Uint8*>(code.data());
    info.code_size = code.size_bytes();
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_samplers = reads.samplers;
    info.num_storage_buffers = reads.buffers;
    info.num_uniform_buffers = reads.uniforms;
    return {check(SDL_CreateGPUShader(device, &info), "a program for the graphics card"), {device}};
}

CardPipeline make_picture_pipeline(SDL_GPUDevice* device, const CardShader& whole, const CardShader& fragment) {
    return pipeline(device, whole, fragment, Does::finishes, SDL_GPU_SAMPLECOUNT_1);
}

void draw_picture(SDL_GPUCommandBuffer* buffer, const CardPipeline& pipeline, SDL_GPUTexture* from, const CardSampler& sampler, SDL_GPUTexture* to) {
    SDL_GPUColorTargetInfo target{};
    target.texture = to;
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.cycle = true;
    SDL_GPURenderPass* const pass = check(SDL_BeginGPURenderPass(buffer, &target, 1, nullptr), "drawing on the graphics card");
    SDL_BindGPUGraphicsPipeline(pass, pipeline.get());
    const SDL_GPUTextureSamplerBinding read{from, sampler.get()};
    SDL_BindGPUFragmentSamplers(pass, 0, &read, 1);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

void CardPainter::Parts::make_pipelines() {
    const CardShader world = make_shader(device, kWorldVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 3, .uniforms = 1});
    const CardShader whole = make_shader(device, kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    const auto lit = [&](std::span<const std::uint32_t> code) { return make_shader(device, code, SDL_GPU_SHADERSTAGE_FRAGMENT, {.uniforms = 1}); };
    solid = pipeline(device, world, lit(kSolidFrag), Does::hides, samples);
    cut_out = pipeline(device, world, lit(kCutOutFrag), Does::hides, samples);
    glass = pipeline(device, world, lit(kGlassFrag), Does::tints, samples);
    sky = pipeline(device, whole, lit(kSkyFrag), Does::fills_rest, samples);
    lines = pipeline(device, make_shader(device, kOutlineVert, SDL_GPU_SHADERSTAGE_VERTEX, {.uniforms = 2}), make_shader(device, kOutlineFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {}), Does::outlines, samples);
    debug = pipeline(device, make_shader(device, kDebugVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 1, .uniforms = 1}), make_shader(device, kDebugFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {}), Does::connects, samples);
    flat_boxes = pipeline(device, make_shader(device, kFlatVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 1, .uniforms = 1}), make_shader(device, kFlatFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {}),
                          Does::lies_on_top, SDL_GPU_SAMPLECOUNT_1);
    finish = make_picture_pipeline(device, whole, make_shader(device, kFinishFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}));
    const SDL_GPUSamplerCreateInfo info{};
    nearest = {check(SDL_CreateGPUSampler(device, &info), "a sampler of the graphics card"), {device}};
}

CardTexture make_texture(SDL_GPUDevice* device, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int wide, int high, SDL_GPUSampleCount count) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = static_cast<Uint32>(wide);
    info.height = static_cast<Uint32>(high);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = count;
    return {check(SDL_CreateGPUTexture(device, &info), "no memory for a picture on the graphics card"), {device}};
}

void CardPainter::Parts::resize(int wide, int high) {
    if (wide <= 0 || high <= 0) {
        throw std::invalid_argument("a picture needs a size");
    }
    width = wide;
    height = high;
    const auto part = [&](int side) { return std::max(1, static_cast<int>(std::lround(side * share))); };
    scene = {part(wide), part(high)};
    drawn = false;
    // The old ones go first: two sets of a large picture need not fit beside each other.
    edges.reset();
    light.reset();
    depth.reset();
    small.reset();
    picture.reset();
    if (samples != SDL_GPU_SAMPLECOUNT_1) {
        edges = make_texture(device, kLightFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, scene.width, scene.height, samples);
    }
    constexpr SDL_GPUTextureUsageFlags kDrawnAndRead = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    light = make_texture(device, kLightFormat, kDrawnAndRead, scene.width, scene.height);
    depth = make_texture(device, kDepthFormat, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, scene.width, scene.height, samples);
    picture = make_texture(device, kPictureFormat, kDrawnAndRead, wide, high);
    if (share < 1) {
        small = make_texture(device, kPictureFormat, kDrawnAndRead, scene.width, scene.height);
        if (!enlarger || made_for != how) {
            enlarger = make_enlarger(how, device);
            made_for = how;
        }
        enlarger->resize(scene, {wide, high});
    }
}

}  // namespace engine
