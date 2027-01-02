// The programs that draw into shadow maps, one for each sort of thing that throws a shadow.
#pragma once

#include "engine/card/painter_parts.hpp"

namespace engine {

struct ShadowPrograms {
    CardPipeline solid, cut_out, models, shapes, shapes_holed;
    CardPipeline shapes_mapped{};  // those with SurfaceMaps that are not everywhere; from the first such material on
};
inline constexpr auto kMapFormat = SDL_GPU_TEXTUREFORMAT_D16_UNORM;  // every card can draw and read it, and it is half as large as D32
// A lamp stands in the middle of its maps; the sun looks at its own from outside.
ShadowPrograms make_shadow_programs(SDL_GPUDevice* device, bool of_lamp);
CardPipeline make_mapped_shadow_program(SDL_GPUDevice* device, bool of_lamp);
inline constexpr auto kBlocksFormat = SDL_GPU_TEXTUREFORMAT_R16G16_UNORM;  // as exact as the maps
CardPipeline make_blocks_program(SDL_GPUDevice* device);
struct AllShadowPrograms {
    explicit AllShadowPrograms(SDL_GPUDevice* device) : of_sun(make_shadow_programs(device, false)), of_lamps(make_shadow_programs(device, true)), blocks(make_blocks_program(device)) {}
    ShadowPrograms of_sun, of_lamps;
    CardPipeline blocks;  // shadow_blocks.frag
};

}  // namespace engine
