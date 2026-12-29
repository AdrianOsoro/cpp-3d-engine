// The programs on the card and the pictures they draw into.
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
constexpr std::uint32_t kFinishFrag[] =
#include "finish.frag.inc"
    ;

struct Reads {
    std::uint32_t samplers = 0, buffers = 0, uniforms = 0;
};

CardShader shader(SDL_GPUDevice* device, std::span<const std::uint32_t> code, SDL_GPUShaderStage stage, const Reads& reads) {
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

enum class Does : std::uint8_t { hides, tints, fills_rest, finishes };

CardPipeline pipeline(SDL_GPUDevice* device, const CardShader& vertex, const CardShader& fragment, Does what, SDL_GPUSampleCount samples) {
    SDL_GPUColorTargetDescription target{};
    target.format = what == Does::finishes ? kPictureFormat : kLightFormat;
    if (what == Does::tints) {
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
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = what == Does::hides || what == Does::tints ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.rasterizer_state.enable_depth_clip = true;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    if (what != Does::finishes) {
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

void CardPainter::Parts::make_pipelines() {
    const CardShader world = shader(device, kWorldVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 3, .uniforms = 1});
    const CardShader whole = shader(device, kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    const auto lit = [&](std::span<const std::uint32_t> code) { return shader(device, code, SDL_GPU_SHADERSTAGE_FRAGMENT, {.uniforms = 1}); };
    solid = pipeline(device, world, lit(kSolidFrag), Does::hides, samples);
    cut_out = pipeline(device, world, lit(kCutOutFrag), Does::hides, samples);
    glass = pipeline(device, world, lit(kGlassFrag), Does::tints, samples);
    sky = pipeline(device, whole, lit(kSkyFrag), Does::fills_rest, samples);
    finish = pipeline(device, whole, shader(device, kFinishFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), Does::finishes, SDL_GPU_SAMPLECOUNT_1);
    const SDL_GPUSamplerCreateInfo info{};
    nearest = {check(SDL_CreateGPUSampler(device, &info), "a sampler of the graphics card"), {device}};
}

CardTexture CardPainter::Parts::texture(SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int wide, int high, SDL_GPUSampleCount count) const {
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
    drawn = false;
    // The old ones go first: two sets of a large picture need not fit beside each other.
    edges.reset();
    light.reset();
    depth.reset();
    picture.reset();
    if (samples != SDL_GPU_SAMPLECOUNT_1) {
        edges = texture(kLightFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, wide, high, samples);
    }
    constexpr SDL_GPUTextureUsageFlags kDrawnAndRead = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    light = texture(kLightFormat, kDrawnAndRead, wide, high, SDL_GPU_SAMPLECOUNT_1);
    depth = texture(kDepthFormat, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, wide, high, samples);
    picture = texture(kPictureFormat, kDrawnAndRead, wide, high, SDL_GPU_SAMPLECOUNT_1);
}

}  // namespace engine
