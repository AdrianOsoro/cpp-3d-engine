// The programs on the card and the pictures they draw into.
#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/card/card_eye.hpp"
#include "engine/card/glow.hpp"
#include "engine/card/occlusion.hpp"
#include "engine/card/models.hpp"
#include "engine/card/shapes.hpp"
#include "engine/card/view_state.hpp"
#include "engine/card/puffs.hpp"
#include "engine/card/water.hpp"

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
constexpr std::uint32_t kThingVert[] =
#include "thing.vert.inc"
    ;
constexpr std::uint32_t kThingSolidFrag[] =
#include "thing_solid.frag.inc"
    ;
constexpr std::uint32_t kThingCutOutFrag[] =
#include "thing_cut_out.frag.inc"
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

struct Into {
    std::size_t pictures = 1;
    bool only_first = false;  // the others are there, and stay as they are
};

enum class Does : std::uint8_t { hides, hides_from_both_sides, leaves_depth, leaves_depth_from_both_sides, meets_depth, meets_depth_from_both_sides, tints, tints_from_behind, outlines, fills_rest, finishes, mixes, lies_on_top, connects, connects_through };

CardPipeline pipeline(SDL_GPUDevice* device, const char* name, const CardShader& vertex, const CardShader& fragment, Does what, SDL_GPUSampleCount samples, SDL_GPUTextureFormat format, Into into = {}) {
    const bool connects = what == Does::connects || what == Does::connects_through;
    SDL_GPUColorTargetDescription target{};
    target.format = format;
    if (what == Does::tints || what == Does::tints_from_behind || what == Does::outlines || what == Does::lies_on_top || what == Does::mixes || connects) {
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
    info.primitive_type = connects ? SDL_GPU_PRIMITIVETYPE_LINELIST : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    const bool only_depth = what == Does::leaves_depth || what == Does::leaves_depth_from_both_sides, meets = what == Does::meets_depth || what == Does::meets_depth_from_both_sides;
    info.rasterizer_state.cull_mode = what == Does::hides || what == Does::tints || what == Does::leaves_depth || what == Does::meets_depth ? SDL_GPU_CULLMODE_BACK : what == Does::tints_from_behind ? SDL_GPU_CULLMODE_FRONT : SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.rasterizer_state.enable_depth_clip = true;
    if (only_depth) {
        target.blend_state.enable_color_write_mask = true;  // and the mask is empty
    }
    std::vector<SDL_GPUColorTargetDescription> targets(into.pictures, target);
    if (into.only_first) {
        for (SDL_GPUColorTargetDescription& other : std::span(targets).subspan(1)) {
            other.blend_state = {};
            other.blend_state.enable_color_write_mask = true;  // and the mask is empty
        }
    }
    info.target_info.color_target_descriptions = targets.data();
    info.target_info.num_color_targets = static_cast<Uint32>(targets.size());
    if (what != Does::finishes && what != Does::mixes && what != Does::lies_on_top) {
        info.multisample_state.sample_count = samples;
        info.target_info.has_depth_stencil_target = true;
        info.target_info.depth_stencil_format = kDepthFormat;
        info.depth_stencil_state.enable_depth_test = what != Does::connects_through;
        info.depth_stencil_state.enable_depth_write = what == Does::hides || what == Does::hides_from_both_sides || only_depth;
        // The sky lies at depth 0, exactly where nothing else was drawn.
        info.depth_stencil_state.compare_op = meets ? SDL_GPU_COMPAREOP_EQUAL : what == Does::fills_rest ? SDL_GPU_COMPAREOP_GREATER_OR_EQUAL : SDL_GPU_COMPAREOP_GREATER;
    }
    return make_pipeline(device, name, info);
}

Does does(Cover cover) {
    switch (cover) {
        case Cover::clear: return Does::tints;
        case Cover::clear_back: return Does::tints_from_behind;
        case Cover::holed: return Does::hides_from_both_sides;
        case Cover::ahead: return Does::leaves_depth;
        case Cover::meets: return Does::meets_depth;
        case Cover::cut: return Does::leaves_depth_from_both_sides;
        case Cover::kept: return Does::meets_depth_from_both_sides;
        case Cover::whole: break;
    }
    return Does::hides;
}

}  // namespace

CardShader make_shader(SDL_GPUDevice* device, const char* name, std::span<const std::uint32_t> code, SDL_GPUShaderStage stage, const ShaderReads& reads) {
    SDL_GPUShaderCreateInfo info{};
    info.code = reinterpret_cast<const Uint8*>(code.data());
    info.code_size = code.size_bytes();
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_samplers = reads.samplers;
    info.num_storage_buffers = reads.buffers;
    info.num_uniform_buffers = reads.uniforms;
    return make_shader(device, name, info);
}

CardPipeline make_scene_pipeline(SDL_GPUDevice* device, const char* name, const CardShader& vertex, const CardShader& fragment, Cover cover, SDL_GPUSampleCount samples, bool over_time) {
    return pipeline(device, name, vertex, fragment, does(cover), samples, kLightFormat, {.pictures = over_time ? 2U : 1U, .only_first = true});
}

CardPipeline make_moving_pipeline(SDL_GPUDevice* device, const char* name, const CardShader& vertex, const CardShader& fragment, Cover cover, SDL_GPUSampleCount samples) {
    return pipeline(device, name, vertex, fragment, does(cover), samples, kLightFormat, {.pictures = 2});
}

SDL_GPUColorTargetDescription left_alone() {
    SDL_GPUColorTargetDescription target{};
    target.format = kLightFormat;
    target.blend_state.enable_color_write_mask = true;  // and the mask is empty
    return target;
}

CardPipeline make_picture_pipeline(SDL_GPUDevice* device, const char* name, const CardShader& whole, const CardShader& fragment, SDL_GPUTextureFormat format, bool mixes, std::size_t pictures) {
    return pipeline(device, name, whole, fragment, mixes ? Does::mixes : Does::finishes, SDL_GPU_SAMPLECOUNT_1, format, {.pictures = pictures});
}

void draw_picture(SDL_GPUCommandBuffer* buffer, const char* name, const CardPipeline& pipeline, SDL_GPUTexture* from, const CardSampler& sampler, SDL_GPUTexture* to, bool keeps) {
    SDL_GPUColorTargetInfo target{};
    target.texture = to;
    target.load_op = keeps ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;
    // Asked to cycle, SDL makes a second picture if the card still reads the first, and prepares it in this very work. If that is then
    // cancelled, because the card refused something, the second one stays unprepared and is used all the same later. So no picture of ours cycles.
    target.cycle = false;
    const RenderPass whole(buffer, name, target);
    SDL_GPURenderPass* const pass = whole.get();
    SDL_BindGPUGraphicsPipeline(pass, pipeline.get());
    const SDL_GPUTextureSamplerBinding read{from, sampler.get()};
    SDL_BindGPUFragmentSamplers(pass, 0, &read, 1);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
}

CardParts::WorldPrograms CardParts::world_programs(SDL_GPUSampleCount with, bool over_time) const {
    WorldPrograms made;
    const Into into{.pictures = over_time ? 2U : 1U, .only_first = true};  // only what moves says how
    const CardShader world = make_shader(device, "world", kWorldVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 3, .uniforms = 1});
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    const auto lit = [&](const char* name, std::span<const std::uint32_t> code, std::uint32_t buffers) { return make_shader(device, name, code, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = kPicturesOfLit, .buffers = buffers, .uniforms = 2}); };
    if (over_time) {
        const auto moves = [&](const char* name, std::span<const std::uint32_t> code) { return make_shader(device, name, code, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = kPicturesOfLit, .buffers = 3, .uniforms = 3}); };
        const CardShader thing = make_shader(device, "things", kThingVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 4, .uniforms = 2});
        made.thing_solid = pipeline(device, "things, solid", thing, moves("things, solid", kThingSolidFrag), Does::hides, with, kLightFormat, {.pictures = 2});
        made.thing_cut_out = pipeline(device, "things, cut out", thing, moves("things, cut out", kThingCutOutFrag), Does::hides, with, kLightFormat, {.pictures = 2});
    }
    made.solid = pipeline(device, "solid", world, lit("solid", kSolidFrag, 3), Does::hides, with, kLightFormat, into);
    made.cut_out = pipeline(device, "cut out", world, lit("cut out", kCutOutFrag, 3), Does::hides, with, kLightFormat, into);
    made.glass = pipeline(device, "glass", world, lit("glass", kGlassFrag, 2), Does::tints, with, kLightFormat, into);
    made.sky = pipeline(device, "sky", whole, make_shader(device, "sky", kSkyFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 2, .uniforms = 1}), Does::fills_rest, with, kLightFormat, into);
    made.lines = pipeline(device, "outline", make_shader(device, "outline", kOutlineVert, SDL_GPU_SHADERSTAGE_VERTEX, {.uniforms = 2}), make_shader(device, "outline", kOutlineFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {}), Does::outlines, with, kLightFormat, into);
    const CardShader debug_ends = make_shader(device, "debug lines", kDebugVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 1, .uniforms = 1});
    const CardShader debug_colour = make_shader(device, "debug lines", kDebugFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.uniforms = 1});
    made.debug = pipeline(device, "debug lines", debug_ends, debug_colour, Does::connects, with, kLightFormat, into);
    made.debug_through = pipeline(device, "debug lines through walls", debug_ends, debug_colour, Does::connects_through, with, kLightFormat, into);
    return made;
}

void CardParts::make_pipelines() {
    programs = world_programs(samples, false);
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    flat_boxes = pipeline(device, "flat boxes", make_shader(device, "flat boxes", kFlatVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 1, .uniforms = 1}), make_shader(device, "flat boxes", kFlatFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {}),
                          Does::lies_on_top, SDL_GPU_SAMPLECOUNT_1, kPictureFormat);
    const CardShader to_colours = make_shader(device, "light to colours", kFinishFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 3, .uniforms = 1});
    finish = make_picture_pipeline(device, "light to colours", whole, to_colours);
    finish_small = make_picture_pipeline(device, "light to colours, to be enlarged", whole, to_colours, kFinePictureFormat);
    SDL_GPUSamplerCreateInfo info{};
    nearest = make_sampler(device, "nearest", info);
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    mixing = make_sampler(device, "mixing four", info);
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    info.max_lod = 16;
    mixing_sizes = make_sampler(device, "mixing four of two sizes", info);
}

CardTexture make_texture(SDL_GPUDevice* device, const char* name, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int wide, int high, SDL_GPUSampleCount count) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = static_cast<Uint32>(wide);
    info.height = static_cast<Uint32>(high);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = count;
    return make_texture(device, name, info);
}

constexpr int kLargest = 16384;  // pixels along one side: what the cards of today can do

void CardParts::resize(CardView& view, int wide, int high) {
    if (wide <= 0 || high <= 0) {
        throw std::invalid_argument("a picture needs a size");
    }
    if (std::max(wide, high) > kLargest) {
        throw std::invalid_argument("a picture of " + std::to_string(wide) + " by " + std::to_string(high) + " is larger than graphics cards can draw");
    }
    view.width = wide;
    view.height = high;
    const auto part = [&](int side) { return std::max(1, static_cast<int>(std::lround(side * view.share))); };
    view.scene = {part(wide), part(high)};
    view.drawn = false;
    // The old ones go first: two sets of a large picture need not fit beside each other.
    view.edges.reset();
    view.light.reset();
    view.depth.reset();
    view.moved.reset();
    view.small.reset();
    view.picture.reset();
    if (samples != SDL_GPU_SAMPLECOUNT_1) {
        view.edges = make_texture(device, "light, all samples", kLightFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, view.scene.width, view.scene.height, samples);
    }
    constexpr SDL_GPUTextureUsageFlags kDrawnAndRead = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    view.light = make_texture(device, "light", kLightFormat, kDrawnAndRead, view.scene.width, view.scene.height);
    view.depth = make_texture(device, "depth", kDepthFormat, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | (view.smoother ? SDL_GPU_TEXTUREUSAGE_SAMPLER : 0), view.scene.width, view.scene.height, samples);
    if (view.smoother) {
        view.moved = make_texture(device, "where things were", kLightFormat, kDrawnAndRead, view.scene.width, view.scene.height);
        view.smoother->resize(view.scene);
    }
    view.glow.use(view.glows, view.eye.used(), view.scene);
    if (view.occlusion) {
        view.occlusion->resize(view.scene);
    }
    if (waters->any()) {
        view.waters.take_beds({});  // first, as all pictures of the old size
        view.waters.take_beds(waters->bed_picture(view.scene));
    }
    if (view.share < 1) {
        view.small = make_texture(device, "picture, not yet enlarged", kFinePictureFormat, kDrawnAndRead, view.scene.width, view.scene.height);
        if (!view.enlarger || view.made_for != view.how) {
            view.enlarger = make_enlarger(view.how, device);
            view.made_for = view.how;
        }
        view.enlarger->resize(view.scene, {wide, high});
    }
    // Last: as long as it is not there, the next one to draw knows that the card refused something, and asks for all of it again.
    view.picture = make_texture(device, "picture", kPictureFormat, kDrawnAndRead, wide, high);
}

}  // namespace engine
