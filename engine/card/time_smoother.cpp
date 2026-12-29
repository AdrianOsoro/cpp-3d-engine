#include "engine/card/time_smoother.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

#include "engine/card/painter_parts.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kWholeVert[] =
#include "whole.vert.inc"
    ;
constexpr std::uint32_t kSmoothFrag[] =
#include "smooth_time.frag.inc"
    ;

constexpr float kJump = 32;  // metres. Nobody goes so far from one picture to the next, so the eye is somewhere else now
constexpr int kPlaces = 8;   // in a pixel, visited in turn

struct Cameras {  // see smooth_time.frag
    std::array<float, 4> right, up, forward, old_right, old_up, old_forward, moved, sizes, shift;
};

// Numbers from 0 to 1 that fill the space between evenly, however many of them one takes.
float halton(std::size_t index, std::size_t base) {
    float out = 0, part = 1;
    for (; index > 0; index /= base) {
        part /= static_cast<float>(base);
        out += part * static_cast<float>(index % base);
    }
    return out;
}

}  // namespace

TimeSmoother::TimeSmoother(SDL_GPUDevice* device) : device_(device) {
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    pipeline_ = make_picture_pipeline(device, "smooth over time", whole, make_shader(device, "smooth over time", kSmoothFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 3, .uniforms = 1}), kLightFormat, 2);
    SDL_GPUSamplerCreateInfo info{};
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    nearest_ = make_sampler(device, "single pixels", info);
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    mixing_ = make_sampler(device, "mixing", info);
}

void TimeSmoother::resize(PictureSize full) {
    if (kept_[0] && full.width == full_.width && full.height == full_.height) {
        return;
    }
    full_ = full;
    forget();
    for (CardTexture& one : {std::ref(kept_[0]), std::ref(kept_[1]), std::ref(light_)}) {
        one.reset();
        one = make_texture(device_, "smooth over time", kLightFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, full.width, full.height);
    }
}

void TimeSmoother::begin(const Camera& camera, PictureSize scene) {
    camera_ = camera;
    scene_ = scene;
    if (before_) {
        const Vec3 moved = camera.eye - before_->eye;
        if (dot(moved, moved) > kJump * kJump) {
            forget();
        }
    }
    if (!before_) {
        pictures_ = 0;
    }
    // A pixel of the finished picture is a small part of one that was drawn, so it takes more of them until each had its turn.
    const double share = static_cast<double>(scene.width) / full_.width;
    const auto places = static_cast<std::size_t>(std::lround(kPlaces / (share * share)));
    const std::size_t place = pictures_++ % places;
    shift_ = {halton(place + 1, 2) - 0.5F, halton(place + 1, 3) - 0.5F};
}

SDL_GPUTexture* TimeSmoother::run(SDL_GPUCommandBuffer* buffer, SDL_GPUTexture* light, SDL_GPUTexture* depth) {
    const Camera& old = before_ ? *before_ : camera_;
    const auto four = [](Vec3 v, float w) { return std::array{v.x, v.y, v.z, w}; };
    const Cameras cameras{four(camera_.right, camera_.half_width),
                          four(camera_.up, camera_.half_height),
                          four(camera_.forward, camera_.nearest),
                          four(old.right, old.half_width),
                          four(old.up, old.half_height),
                          four(old.forward, old.nearest),
                          four(camera_.eye - old.eye, before_ ? 1 : 0),
                          {static_cast<float>(scene_.width), static_cast<float>(scene_.height), static_cast<float>(full_.width), static_cast<float>(full_.height)},
                          {shift_[0], shift_[1], 0, 0}};
    SDL_PushGPUFragmentUniformData(buffer, 0, &cameras, sizeof(cameras));
    SDL_GPUTexture* const from = kept_[newest_].get();
    newest_ = 1 - newest_;
    std::array<SDL_GPUColorTargetInfo, 2> targets{};
    targets[0].texture = light_.get();
    targets[1].texture = kept_[newest_].get();
    for (SDL_GPUColorTargetInfo& one : targets) {
        one.load_op = SDL_GPU_LOADOP_DONT_CARE;
        one.store_op = SDL_GPU_STOREOP_STORE;
    }
    const RenderPass whole(buffer, "smooth over time", targets);
    SDL_BindGPUGraphicsPipeline(whole.get(), pipeline_.get());
    const std::array<SDL_GPUTextureSamplerBinding, 3> read{{{light, nearest_.get()}, {depth, nearest_.get()}, {from, mixing_.get()}}};
    SDL_BindGPUFragmentSamplers(whole.get(), 0, read.data(), 3);
    SDL_DrawGPUPrimitives(whole.get(), 3, 1, 0, 0);
    before_ = camera_;
    return light_.get();
}

}  // namespace engine
