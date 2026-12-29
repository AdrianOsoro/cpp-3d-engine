// The map of the clouds, drawn once by the card itself (shaders/clouds.frag), and the table of the clear sky.
#include <algorithm>
#include <stdfloat>
#include <utility>

#include "engine/card/painter_parts.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kWholeVert[] =
#include "whole.vert.inc"
    ;
constexpr std::uint32_t kCloudsFrag[] =
#include "clouds.frag.inc"
    ;

constexpr std::uint32_t kSoftenFrag[] =
#include "soften.frag.inc"
    ;

constexpr int kMapEdge = 2048;  // about 14 texels to a degree, half as many as a screen of 1920 has pixels: clouds are soft
constexpr int kStrips = 64;     // each sent off by itself, some 20 ms of work, so that the desktop gets its turn in between

}  // namespace

void CardPainter::Parts::use_daylight(const Daylight& now) {
    constexpr int kAcross = static_cast<int>(Daylight::kAcross), kUp = static_cast<int>(Daylight::kUp);
    CardTexture first;
    if (!sky_table) {
        first = make_texture(device, "sky table", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_SAMPLER, kAcross, kUp);
    }
    const auto bytes = static_cast<std::uint32_t>(now.sky.size() * 4 * sizeof(std::float16_t));  // not every card can mix 32-bit numbers
    const CardTransfer way = make_transfer(device, "sky table on its way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
    auto* to = static_cast<std::float16_t*>(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"));
    for (const std::array<float, 4>& one : now.sky) {
        to = std::ranges::transform(one, to, [](float number) { return static_cast<std::float16_t>(number); }).out;
    }
    SDL_UnmapGPUTransferBuffer(device, way.get());
    Commands work(device);
    {
        const CopyPass pass(work.get(), "send the sky table");
        const SDL_GPUTextureTransferInfo from{way.get(), 0, 0, 0};
        SDL_GPUTextureRegion region{};
        region.texture = first ? first.get() : sky_table.get();
        region.w = static_cast<Uint32>(kAcross);
        region.h = static_cast<Uint32>(kUp);
        region.d = 1;
        SDL_UploadToGPUTexture(pass.get(), &from, &region, true);
    }
    work.hand_in("the graphics card did not take the sky");
    if (first) {
        sky_table = std::move(first);
    }
    day = now;
    make_clouds(cloudy);
}

void CardPainter::Parts::make_clouds(bool wanted) {
    const int edge = wanted ? kMapEdge : 1;  // without clouds one empty texel, because the sky's program wants to be given something
    // 16 bits for each number: with 8 the edges of thin clouds showed as lines. The map takes 32 MB of the card's memory so, not 16.
    const auto map = [&](const char* name) { return make_texture(device, name, kLightFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, edge, edge); };
    CardTexture soft = map("cloud map");
    const CardTexture grainy = map("cloud map, still grainy");
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    const CardPipeline soften = make_picture_pipeline(device, "soften", whole, make_shader(device, "soften", kSoftenFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), kLightFormat);
    const CardPipeline pipeline = make_picture_pipeline(device, "clouds", whole,
                                                        make_shader(device, "clouds", kCloudsFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.uniforms = 1}), kLightFormat);
    Frame frame{};
    frame.to_sun = four(day.to_sun, day.haze_metres);
    const int strips = wanted ? kStrips : 1;
    for (int i = 0; i < strips; ++i) {
        Commands work(device);
        SDL_GPUCommandBuffer* const buffer = work.get();
        SDL_PushGPUFragmentUniformData(buffer, 0, &frame, sizeof(frame));
        SDL_GPUColorTargetInfo target{};
        target.texture = grainy.get();
        target.load_op = i == 0 ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        target.store_op = SDL_GPU_STOREOP_STORE;
        {
            const RenderPass pass(buffer, "draw the clouds", target);
            if (wanted) {
                SDL_BindGPUGraphicsPipeline(pass.get(), pipeline.get());
                const SDL_Rect strip{0, edge * i / strips, edge, edge / strips};
                SDL_SetGPUScissor(pass.get(), &strip);
                SDL_DrawGPUPrimitives(pass.get(), 3, 1, 0, 0);
            }
        }
        if (i == strips - 1) {
            draw_picture(buffer, "soften the clouds", soften, grainy.get(), mixing, soft.get());
        }
        work.hand_in("the graphics card did not take the clouds");
    }
    cloud_map = std::move(soft);  // only now: if anything was refused, the old sky is still whole
    cloudy = wanted;
}

void CardPainter::draw_clouds(bool wanted) {
    if (wanted != parts_->cloudy) {
        parts_->make_clouds(wanted);
    }
}

}  // namespace engine
