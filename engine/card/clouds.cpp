// The map of the clouds, drawn once by the card itself (shaders/clouds.frag), and the table of the clear sky.
#include <algorithm>
#include <cmath>
#include <stdfloat>
#include <utility>

#include "engine/card/view_state.hpp"
#include "engine/view/surface.hpp"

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

constexpr std::uint32_t kShrinkFrag[] =
#include "glow_down.frag.inc"
    ;

constexpr int kMapEdge = 2048;  // about 14 texels to a degree, half as many as a screen of 1920 has pixels: clouds are soft
constexpr Uint32 kSmallEdge = 512, kSmallSizes = 9;  // of the copy to mirror, 3 MB. Waves and rough surfaces blur it more

// The map is made in tiles, and a few of them are one piece of work. Nothing else gets a turn on the card while it is busy with one, so
// that no piece may take long: about 4 ms on a Radeon 780M. Tiles near the horizon take up to twenty times as long as those above,
// and so do those with thick clouds, which lie side by side. So the tiles of a piece come from all over the sky.
constexpr int kTiles = 32, kAllTiles = kTiles * kTiles;
constexpr int kFurther = 343;       // from one tile to the next. Odd, so that it meets each once
constexpr float kMostWork = 3.3F;   // in one piece, by the guess below
constexpr float kFadeIn = 1.0F / 90;  // in each picture

// About how many milliseconds a tile takes; 0 if it lies outside the round map.
float work_in(int tile) {
    const auto ends = [](int at) {
        const float low = std::abs(static_cast<float>(at) * 2 / kTiles - 1), high = std::abs(static_cast<float>(at + 1) * 2 / kTiles - 1);
        return std::pair(std::min(low, high), std::max(low, high));  // the end nearer to the middle, and the other
    };
    const auto [near_x, far_x] = ends(tile % kTiles);
    const auto [near_y, far_y] = ends(tile / kTiles);
    const float furthest = std::min(far_x * far_x + far_y * far_y, 1.0F);
    return near_x * near_x + near_y * near_y >= 1 ? 0 : 0.2F + 2 * furthest * furthest * furthest * furthest;
}

}  // namespace

void CardParts::use_daylight(const Daylight& now) {
    // Under the sky itself lie the blurred ones, two side by side, and under those what surfaces mirror.
    static_assert(Daylight::kAcross == 2 * Daylight::kSoftAcross && Daylight::kSoft % 2 == 0 && Daylight::kAcross == kMirrorTable);
    static const std::vector<std::array<float, 4>> kMirrors = mirror_table();
    constexpr int kAcross = static_cast<int>(Daylight::kAcross), kUp = static_cast<int>(Daylight::kUp + Daylight::kSoft / 2 * Daylight::kSoftUp + kMirrorTable);
    Daylight today = now;
    soften(today);
    CardTexture first;
    if (!sky_table) {
        first = make_texture(device, "sky table", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREUSAGE_SAMPLER, kAcross, kUp);
    }
    const auto bytes = static_cast<std::uint32_t>(static_cast<std::size_t>(kAcross * kUp) * 4 * sizeof(std::float16_t));  // not every card can mix 32-bit numbers
    const CardTransfer way = make_transfer(device, "sky table on its way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
    auto* to = static_cast<std::float16_t*>(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"));
    const auto put = [&](const std::array<float, 4>& one) { to = std::ranges::transform(one, to, [](float number) { return static_cast<std::float16_t>(number); }).out; };
    std::ranges::for_each(today.sky, put);
    for (std::size_t row = 0; row < Daylight::kSoft / 2 * Daylight::kSoftUp; ++row) {
        const std::size_t pair = row / Daylight::kSoftUp * 2, up = row % Daylight::kSoftUp;
        for (std::size_t across = 0; across < Daylight::kAcross; ++across) {
            const std::size_t layer = pair + across / Daylight::kSoftAcross;
            const Vec3 seen = today.soft[(layer * Daylight::kSoftUp + up) * Daylight::kSoftAcross + across % Daylight::kSoftAcross];
            put({seen.x, seen.y, seen.z, 0});
        }
    }
    std::ranges::for_each(kMirrors, put);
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
    day = std::move(today);
    ++changes;
    make_clouds(cloudy, Clouds::at_once);
}

void CardParts::begin_clouds(bool wanted) {
    const int edge = wanted ? kMapEdge : 1;  // without clouds one empty texel, because the sky's program wants to be given something
    // 16 bits for each number: with 8 the edges of thin clouds showed as lines. The map takes 32 MB of the card's memory so, not 16.
    const auto map = [&](const char* name) { return make_texture(device, name, kLightFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, edge, edge); };
    auto work = std::make_unique<CloudWork>();
    work->soft = map("cloud map");
    work->grainy = map("cloud map, still grainy");
    SDL_GPUTextureCreateInfo copy{};
    copy.type = SDL_GPU_TEXTURETYPE_2D;
    copy.format = kLightFormat;
    copy.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    copy.width = copy.height = wanted ? kSmallEdge : 1;
    copy.layer_count_or_depth = 1;
    copy.num_levels = wanted ? kSmallSizes : 1;
    work->small = make_texture(device, "mirrored clouds", copy);
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    work->soften = make_picture_pipeline(device, "soften", whole, make_shader(device, "soften", kSoftenFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), kLightFormat);
    work->clouds = make_picture_pipeline(device, "clouds", whole, make_shader(device, "clouds", kCloudsFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.uniforms = 1}), kLightFormat);
    work->shrink = make_picture_pipeline(device, "clouds to mirror", whole, make_shader(device, "clouds to mirror", kShrinkFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), kLightFormat);
    work->next = wanted ? 0 : kAllTiles;
    cloud_work = std::move(work);
    cloudy = wanted;
}

// The next piece, or the last touch. Each is handed in by itself, so that pictures get their turn in between. If the card refuses
// one, the same comes again at the next call.
void CardParts::go_on_with_clouds() {
    CloudWork& now = *cloud_work;
    Commands work(device);
    SDL_GPUCommandBuffer* const buffer = work.get();
    int next = now.next;
    const bool last = next == kAllTiles;
    if (last && !cloudy) {
        for (SDL_GPUTexture* const empty : {now.soft.get(), now.small.get()}) {
            SDL_GPUColorTargetInfo target{};
            target.texture = empty;
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = SDL_GPU_STOREOP_STORE;
            const RenderPass pass(buffer, "no clouds", target);
        }
    } else if (last) {
        draw_picture(buffer, "soften the clouds", now.soften, now.grainy.get(), mixing, now.soft.get());
        draw_picture(buffer, "clouds to mirror", now.shrink, now.soft.get(), mixing, now.small.get());
        SDL_GenerateMipmapsForGPUTexture(buffer, now.small.get());
    } else {
        FrameUniform frame{};
        frame.to_sun = four(day.to_sun, day.haze_metres);
        SDL_PushGPUFragmentUniformData(buffer, 0, &frame, sizeof(frame));
        SDL_GPUColorTargetInfo target{};
        target.texture = now.grainy.get();
        target.load_op = next == 0 ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        target.store_op = SDL_GPU_STOREOP_STORE;
        const RenderPass pass(buffer, "draw the clouds", target);
        SDL_BindGPUGraphicsPipeline(pass.get(), now.clouds.get());
        for (float sum = 0; next < kAllTiles; ++next) {
            const int tile = next * kFurther % kAllTiles;
            const float more = work_in(tile);
            if (sum > 0 && sum + more > kMostWork) {
                break;
            }
            sum += more;
            if (more > 0) {
                constexpr int kEdge = kMapEdge / kTiles;
                const SDL_Rect place{tile % kTiles * kEdge, tile / kTiles * kEdge, kEdge, kEdge};
                SDL_SetGPUScissor(pass.get(), &place);
                SDL_DrawGPUPrimitives(pass.get(), 3, 1, 0, 0);
            }
        }
    }
    work.hand_in("the graphics card did not take the clouds");
    now.next = next;
    if (last) {
        cloud_map = std::move(now.soft);
        mirrored_clouds = std::move(now.small);
        cloud_share = 0;
        cloud_work.reset();
    }
}

// Before the first picture of each frame, but not before a view's very first one, which should not have to wait.
void CardParts::step_clouds(const CardView& view) {
    if (cloud_work && view.drawn) {
        go_on_with_clouds();
    } else if (!cloud_work) {
        cloud_share = std::min(cloud_share + kFadeIn, 1.0F);
    }
}

void CardParts::make_clouds(bool wanted, Clouds when) {
    const bool before = cloudy;
    try {
        begin_clouds(wanted);
        while (cloud_work && when == Clouds::at_once) {
            go_on_with_clouds();
        }
    } catch (...) {
        cloud_work.reset();  // the old sky is still whole
        cloudy = before;
        throw;
    }
    if (when == Clouds::at_once) {
        cloud_share = 1;
    }
}

void CardParts::draw_clouds(bool wanted, Clouds when) {
    if (wanted != cloudy || (when == Clouds::at_once && !sky_ready())) {
        make_clouds(wanted, when);
    }
}
bool CardParts::sky_ready() const { return !cloud_work && cloud_share >= 1; }

}  // namespace engine
