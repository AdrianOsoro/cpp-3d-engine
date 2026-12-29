// The map of the clouds, drawn once by the card itself (shaders/clouds.frag), the table of the clear sky, and the waves.
#include <algorithm>
#include <stdfloat>

#include "engine/card/painter_parts.hpp"
#include "engine/view/waves.hpp"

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
constexpr int kMapLevels = 8;   // each half as sharp, for clouds in rough water
constexpr int kStrips = 64;     // each sent off by itself, some 20 ms of work, so that the desktop gets its turn in between
constexpr int kStrips = 64;     // each sent off by itself, some 20 ms of work, so that the desktop gets its turn in between

}  // namespace

void CardPainter::Parts::use_daylight(const Daylight& now) {
    day = now;
    constexpr int kAcross = static_cast<int>(Daylight::kAcross), kUp = static_cast<int>(Daylight::kUp);
    if (!sky_table) {
        sky_table = make_texture(device, "sky table", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_SAMPLER, kAcross, kUp);
    }
    const auto bytes = static_cast<std::uint32_t>(day.sky.size() * 4 * sizeof(std::float16_t));  // not every card can mix 32-bit numbers
    const CardTransfer way = make_transfer(device, "sky table on its way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
    auto* to = static_cast<std::float16_t*>(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"));
    for (const std::array<float, 4>& one : day.sky) {
        to = std::ranges::transform(one, to, [](float number) { return static_cast<std::float16_t>(number); }).out;
    }
    SDL_UnmapGPUTransferBuffer(device, way.get());
    SDL_GPUCommandBuffer* const buffer = check(SDL_AcquireGPUCommandBuffer(device), "the graphics card");
    {
        const CopyPass pass(buffer, "send the sky table");
        const SDL_GPUTextureTransferInfo from{way.get(), 0, 0, 0};
        SDL_GPUTextureRegion region{};
        region.texture = sky_table.get();
        region.w = static_cast<Uint32>(kAcross);
        region.h = static_cast<Uint32>(kUp);
        region.d = 1;
        SDL_UploadToGPUTexture(pass.get(), &from, &region, true);
    }
    check(SDL_SubmitGPUCommandBuffer(buffer), "the graphics card did not take the sky");
    make_clouds(cloudy);
}

void CardPainter::Parts::make_clouds(bool wanted) {
    cloudy = wanted;
    const int edge = wanted ? kMapEdge : 1;  // without clouds one empty texel, because the sky's program wants to be given something
    cloud_map.reset();
    const int levels = wanted ? kMapLevels : 1;
    const auto map = [&](const char* name, int deep) { return make_texture(device, name, kPictureFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, edge, edge, SDL_GPU_SAMPLECOUNT_1, deep); };
    cloud_map = map("cloud map", levels);
    const CardTexture grainy = map("cloud map, still grainy", 1);
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    const CardPipeline soften = make_picture_pipeline(device, "soften", whole, make_shader(device, "soften", kSoftenFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}));
    const CardPipeline pipeline = make_picture_pipeline(device, "clouds", whole,
                                                        make_shader(device, "clouds", kCloudsFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.uniforms = 1}));
    Frame frame{};
    frame.to_sun = four(day.to_sun, day.haze_metres);
    const int strips = wanted ? kStrips : 1;
    for (int i = 0; i < strips; ++i) {
        SDL_GPUCommandBuffer* const buffer = check(SDL_AcquireGPUCommandBuffer(device), "the graphics card");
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
            draw_picture(buffer, "soften the clouds", soften, grainy.get(), mixing, cloud_map.get());
            if (levels > 1) {
                SDL_GenerateMipmapsForGPUTexture(buffer, cloud_map.get());
            }
        }
        check(SDL_SubmitGPUCommandBuffer(buffer), "the graphics card did not take the clouds");
    }
}

void CardPainter::Parts::make_wave_map() {
    const Waves made = make_waves();
    constexpr int kEdge = static_cast<int>(Waves::kEdge);
    waves = make_texture(device, "waves", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_SNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, kEdge, kEdge, SDL_GPU_SAMPLECOUNT_1, static_cast<int>(made.levels.size()));
    std::size_t bytes = 0;
    for (const auto& level : made.levels) {
        bytes += std::span(level).size_bytes();
    }
    const CardTransfer way = make_transfer(device, "waves on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(bytes));
    auto* to = static_cast<Waves::Point*>(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"));
    for (const auto& level : made.levels) {
        to = std::ranges::copy(level, to).out;
    }
    SDL_UnmapGPUTransferBuffer(device, way.get());
    SDL_GPUCommandBuffer* const buffer = check(SDL_AcquireGPUCommandBuffer(device), "the graphics card");
    {
        const CopyPass pass(buffer, "send the waves");
        SDL_GPUTextureTransferInfo from{way.get(), 0, 0, 0};
        SDL_GPUTextureRegion region{};
        region.texture = waves.get();
        region.d = 1;
        for (const auto& level : made.levels) {
            region.w = region.h = static_cast<Uint32>(kEdge) >> region.mip_level;
            SDL_UploadToGPUTexture(pass.get(), &from, &region, false);
            from.offset += static_cast<Uint32>(std::span(level).size_bytes());
            ++region.mip_level;
        }
    }
    check(SDL_SubmitGPUCommandBuffer(buffer), "the graphics card did not take the waves");
}

void CardPainter::draw_clouds(bool wanted) {
    if (wanted != parts_->cloudy) {
        parts_->make_clouds(wanted);
    }
}

}  // namespace engine
