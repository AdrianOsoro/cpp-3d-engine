#include "engine/card/time_smoother.hpp"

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

// While nothing changes, all pictures from the tenth on count the same: so the mean comes to rest, and after kReady of them it stays as it
// is and nothing is worked out any more. Eight rounds are enough for that; what is left from the time before is a twentieth.
constexpr int kEven = 10, kReady = 8 * kPlaces;

struct Cameras {  // see smooth_time.frag
    std::array<float, 4> right, up, forward, old_right, old_up, old_forward, moved, size, settle;
};

// Numbers from 0 to 1 that fill the space between evenly, however many of them one takes (Halton's).
float evenly(std::size_t index, std::size_t base) {
    float out = 0, part = 1;
    for (; index > 0; index /= base) {
        part /= static_cast<float>(base);
        out += part * static_cast<float>(index % base);
    }
    return out;
}

}  // namespace

SmoothPrograms::SmoothPrograms(SDL_GPUDevice* device) {
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    pipeline = make_picture_pipeline(device, "smooth over time", whole, make_shader(device, "smooth over time", kSmoothFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 4, .uniforms = 1}), kLightFormat, false, 2);
    SDL_GPUSamplerCreateInfo info{};
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    nearest = make_sampler(device, "single pixels", info);
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    mixing = make_sampler(device, "mixing four", info);
}

void TimeSmoother::resize(PictureSize scene) {
    forget();
    size_ = scene;
    const std::array<CardTexture*, 3> all{&kept_[0], &kept_[1], &light_};
    for (CardTexture* const one : all) {  // the old ones first, as in Parts::resize()
        one->reset();
    }
    for (CardTexture* const one : all) {
        *one = make_texture(device_, one == &light_ ? "light, smooth" : "light of the pictures before", kLightFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, scene.width, scene.height);
    }
}

void TimeSmoother::open(const Camera& camera) {
    if (open_) {
        forget();
    }
    open_ = true;
    if (before_) {
        const Vec3 moved = camera.eye - before_->camera.eye;
        if (dot(moved, moved) > kJump * kJump) {
            forget();
        }
    }
}

void TimeSmoother::begin(const Camera& camera, std::uint64_t content) {
    now_ = {camera, content, before_ && before_->content == content ? before_->unchanged + 1 : 0};
    pictures_ = before_ ? pictures_ + 1 : 0;
    const std::size_t place = pictures_ % kPlaces + 1;  // 0 would be a corner
    shift_ = {evenly(place, 2) - 0.5F, evenly(place, 3) - 0.5F};
}

bool TimeSmoother::rests() const { return now_.unchanged > kReady; }

SDL_GPUTexture* TimeSmoother::run(SDL_GPUCommandBuffer* buffer, const SmoothPrograms& programs, SDL_GPUTexture* light, SDL_GPUTexture* depth, SDL_GPUTexture* moved) {
    if (rests()) {
        return light_.get();
    }
    const Camera &camera = now_.camera, &old = before_ ? before_->camera : camera;
    const Cameras cameras{four(camera.right, camera.half_width),
                          four(camera.up, camera.half_height),
                          four(camera.forward, camera.nearest),
                          four(old.right, old.half_width),
                          four(old.up, old.half_height),
                          four(old.forward, old.nearest),
                          four(camera.eye - old.eye, before_ ? 1 : 0),
                          {static_cast<float>(size_.width), static_cast<float>(size_.height), shift_[0], shift_[1]},
                          {now_.unchanged > 0 ? 1.0F : 0.0F, now_.unchanged >= kEven ? 1 / static_cast<float>(now_.unchanged) : 0.0F, 0, 0}};
    SDL_PushGPUFragmentUniformData(buffer, 0, &cameras, sizeof(cameras));
    std::array<SDL_GPUColorTargetInfo, 2> targets{};
    targets[0].texture = light_.get();
    targets[1].texture = kept_[1 - newest_].get();
    for (SDL_GPUColorTargetInfo& one : targets) {
        one.load_op = SDL_GPU_LOADOP_DONT_CARE;
        one.store_op = SDL_GPU_STOREOP_STORE;
    }
    const RenderPass whole(buffer, "smooth over time", targets);
    SDL_BindGPUGraphicsPipeline(whole.get(), programs.pipeline.get());
    const std::array<SDL_GPUTextureSamplerBinding, 4> read{{{light, programs.nearest.get()}, {depth, programs.nearest.get()}, {kept_[newest_].get(), programs.mixing.get()}, {moved, programs.nearest.get()}}};
    SDL_BindGPUFragmentSamplers(whole.get(), 0, read.data(), 4);
    SDL_DrawGPUPrimitives(whole.get(), 3, 1, 0, 0);
    return light_.get();
}

void TimeSmoother::handed_in() {
    if (now_.unchanged <= kReady) {
        newest_ = 1 - newest_;
    }
    before_ = now_;
    open_ = false;
}

}  // namespace engine
