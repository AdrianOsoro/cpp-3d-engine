#include "engine/card/shadow_programs.hpp"

#include <cstdint>

namespace engine {

namespace {

constexpr std::uint32_t kWholeVert[] =
#include "whole.vert.inc"
    ;
constexpr std::uint32_t kBlocksFrag[] =
#include "shadow_blocks.frag.inc"
    ;
constexpr std::uint32_t kShadowVert[] =
#include "shadow.vert.inc"
    ;
constexpr std::uint32_t kModelShadowVert[] =
#include "model_shadow.vert.inc"
    ;
constexpr std::uint32_t kShapeShadowVert[] =
#include "shape_shadow.vert.inc"
    ;
constexpr std::uint32_t kShapeHoledVert[] =
#include "shape_shadow_holed.vert.inc"
    ;
constexpr std::uint32_t kShapeHoledFrag[] =
#include "shape_shadow_holed.frag.inc"
    ;
constexpr std::uint32_t kShapeMappedVert[] =
#include "shape_mapped_shadow.vert.inc"
    ;
constexpr std::uint32_t kShapeMappedFrag[] =
#include "shape_mapped_shadow.frag.inc"
    ;
constexpr std::uint32_t kShadowFrag[] =
#include "shadow.frag.inc"
    ;
constexpr std::uint32_t kShadowCutOutFrag[] =
#include "shadow_cut_out.frag.inc"
    ;

CardPipeline map_pipeline(SDL_GPUDevice* device, const char* name, const CardShader& vertex, const CardShader& fragment, bool of_lamp) {
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex.get();
    info.fragment_shader = fragment.get();
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;  // sides that face away from the sun are not even listed
    info.rasterizer_state.enable_depth_clip = of_lamp;        // what is nearer to the sun than the map begins counts as its beginning; but that near a lamp is the lamp
    info.target_info.has_depth_stencil_target = true;
    info.target_info.depth_stencil_format = kMapFormat;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    return make_pipeline(device, name, info);
}

}  // namespace

CardPipeline make_blocks_program(SDL_GPUDevice* device) {
    return make_picture_pipeline(device, "blocks of shadow maps", make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {}),
                                 make_shader(device, "blocks of shadow maps", kBlocksFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1, .uniforms = 1}), kBlocksFormat);
}

CardPipeline make_mapped_shadow_program(SDL_GPUDevice* device, bool of_lamp) {
    const char* const name = "shadow of shapes with maps";
    return map_pipeline(device, name, make_shader(device, name, kShapeMappedVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 5, .uniforms = 2}),
                        make_shader(device, name, kShapeMappedFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), of_lamp);
}

ShadowPrograms make_shadow_programs(SDL_GPUDevice* device, bool of_lamp) {
    const CardShader vertex = make_shader(device, "shadow", kShadowVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 2, .uniforms = 1});
    const CardShader nothing = make_shader(device, "shadow of solids", kShadowFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {});
    const CardShader holes = make_shader(device, "shadow with holes", kShadowCutOutFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.uniforms = 1});
    const CardShader of_models = make_shader(device, "shadow of models", kModelShadowVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 3, .uniforms = 2});
    const CardShader of_shapes = make_shader(device, "shadow of shapes", kShapeShadowVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 2, .uniforms = 2});
    const CardShader of_holed = make_shader(device, "shadow of shapes with holes", kShapeHoledVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 3, .uniforms = 2});
    const CardShader holes_in_shapes = make_shader(device, "shadow of shapes with holes", kShapeHoledFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1});
    return {.solid = map_pipeline(device, "shadow of solids", vertex, nothing, of_lamp),
            .cut_out = map_pipeline(device, "shadow with holes", vertex, holes, of_lamp),
            .models = map_pipeline(device, "shadow of models", of_models, nothing, of_lamp),
            .shapes = map_pipeline(device, "shadow of shapes", of_shapes, nothing, of_lamp),
            .shapes_holed = map_pipeline(device, "shadow of shapes with holes", of_holed, holes_in_shapes, of_lamp)};
}

}  // namespace engine
