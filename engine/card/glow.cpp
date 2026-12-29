#include "engine/card/glow.hpp"

#include <algorithm>

namespace engine {

namespace {

constexpr std::uint32_t kWholeVert[] =
#include "whole.vert.inc"
    ;
constexpr std::uint32_t kDownFrag[] =
#include "glow_down.frag.inc"
    ;
constexpr std::uint32_t kUpFrag[] =
#include "glow_up.frag.inc"
    ;

constexpr auto kGlowFormat = SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT;  // half as many bytes as the light has, and no end above either

}  // namespace

Glow::Glow(SDL_GPUDevice* device) : device_(device) {
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    down_ = make_picture_pipeline(device, "glow, smaller", whole, make_shader(device, "glow, smaller", kDownFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), kGlowFormat);
    up_ = make_picture_pipeline(device, "glow, larger", whole, make_shader(device, "glow, larger", kUpFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), kGlowFormat, true);
}

void Glow::use(bool wanted, PictureSize scene) {
    for (std::size_t i = 0; i < kSteps; ++i) {
        steps_[i].reset();
        if (wanted) {
            const int smaller = 4 << i;
            steps_[i] = make_texture(device_, "glow", kGlowFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, std::max(1, scene.width / smaller), std::max(1, scene.height / smaller));
        }
    }
}

void Glow::run(SDL_GPUCommandBuffer* buffer, SDL_GPUTexture* light, const CardSampler& mixing) {
    if (!steps_[0]) {
        return;
    }
    for (std::size_t i = 0; i < kSteps; ++i) {
        draw_picture(buffer, "glow, smaller", down_, i == 0 ? light : steps_[i - 1].get(), mixing, steps_[i].get());
    }
    for (std::size_t i = kSteps - 1; i > 0; --i) {
        draw_picture(buffer, "glow, larger", up_, steps_[i].get(), mixing, steps_[i - 1].get(), true);
    }
}

}  // namespace engine
