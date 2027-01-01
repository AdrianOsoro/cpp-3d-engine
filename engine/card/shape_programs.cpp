// The programs that draw shapes, with and without SurfaceMaps.
#include "engine/card/shapes.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kShapeVert[] =
#include "shape.vert.inc"
    ;
constexpr std::uint32_t kShapeFrag[] =
#include "shape.frag.inc"
    ;

constexpr std::uint32_t kOnlyDepthFrag[] =
#include "only_depth.frag.inc"
    ;
constexpr std::uint32_t kCutFrag[] =
#include "shape_cut.frag.inc"
    ;
constexpr std::uint32_t kHoledFrag[] =
#include "shape_holed.frag.inc"
    ;
constexpr std::uint32_t kHoledMovesFrag[] =
#include "shape_holed_moves.frag.inc"
    ;
constexpr std::uint32_t kGlassFrag[] =
#include "shape_glass.frag.inc"
    ;
constexpr std::uint32_t kMovesVert[] =
#include "shape_moves.vert.inc"
    ;
constexpr std::uint32_t kMovesFrag[] =
#include "shape_moves.frag.inc"
    ;
constexpr std::uint32_t kMappedVert[] =
#include "shape_mapped.vert.inc"
    ;
constexpr std::uint32_t kMappedMovesVert[] =
#include "shape_mapped_moves.vert.inc"
    ;
constexpr std::uint32_t kMappedFrag[] =
#include "shape_mapped.frag.inc"
    ;
constexpr std::uint32_t kMappedMovesFrag[] =
#include "shape_mapped_moves.frag.inc"
    ;
constexpr std::uint32_t kMappedGlassFrag[] =
#include "shape_mapped_glass.frag.inc"
    ;

}  // namespace

Shapes::Programs Shapes::programs(SDL_GPUDevice* device, SDL_GPUSampleCount samples, bool over_time, bool mapped) {
    const CardShader corners = make_shader(device, "shapes", kShapeVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 3, .uniforms = 2});
    const auto still = [&](const char* name, std::span<const std::uint32_t> code, Cover cover) {
        return make_scene_pipeline(device, name, corners, make_shader(device, name, code, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = kPicturesOfLit, .buffers = 2, .uniforms = 2}), cover, samples, over_time);
    };
    Programs made{.ahead = make_scene_pipeline(device, "how near shapes are", corners, make_shader(device, "how near shapes are", kOnlyDepthFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {}), Cover::ahead, samples, over_time),
                  .cut = still("holes of shapes", kCutFrag, Cover::cut), .still = still("shapes", kShapeFrag, Cover::meets), .holed = still("shapes with holes", kHoledFrag, Cover::kept), .moving = {}, .holed_moving = {}, .clear = still("shapes of glass", kGlassFrag, Cover::clear)};
    if (over_time) {
        const CardShader moving = make_shader(device, "shapes that move", kMovesVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 5, .uniforms = 2});
        const auto moves = [&](const char* name, std::span<const std::uint32_t> code, Cover cover) {
            return make_moving_pipeline(device, name, moving, make_shader(device, name, code, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = kPicturesOfLit, .buffers = 2, .uniforms = 3}), cover, samples);
        };
        made.moving = moves("shapes that move", kMovesFrag, Cover::meets);
        made.holed_moving = moves("shapes with holes that move", kHoledMovesFrag, Cover::kept);
    }
    if (mapped) {
        made.mapped = mapped_programs(device, samples, over_time);
    }
    return made;
}

// How near they are is found by the programs of all shapes, for they put a corner at the same place to the last bit.
Shapes::MappedPrograms Shapes::mapped_programs(SDL_GPUDevice* device, SDL_GPUSampleCount samples, bool over_time) {
    const ShaderReads reads{.samplers = kPicturesOfMapped, .buffers = 2, .uniforms = 2};
    const CardShader corners = make_shader(device, "shapes with maps", kMappedVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 5, .uniforms = 2});
    const auto still = [&](const char* name, std::span<const std::uint32_t> code, Cover cover) { return make_scene_pipeline(device, name, corners, make_shader(device, name, code, SDL_GPU_SHADERSTAGE_FRAGMENT, reads), cover, samples, over_time); };
    MappedPrograms made{.still = still("shapes with maps", kMappedFrag, Cover::meets), .moving = {}, .clear = still("shapes of glass with maps", kMappedGlassFrag, Cover::clear)};
    if (over_time) {
        const CardShader moving = make_shader(device, "shapes with maps that move", kMappedMovesVert, SDL_GPU_SHADERSTAGE_VERTEX, {.buffers = 7, .uniforms = 2});
        ShaderReads more = reads;
        more.uniforms = 3;
        made.moving = make_moving_pipeline(device, "shapes with maps that move", moving, make_shader(device, "shapes with maps that move", kMappedMovesFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, more), Cover::meets, samples);
    }
    return made;
}

}  // namespace engine
