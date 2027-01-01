#include "engine/card/glow.hpp"

#include <algorithm>
#include <utility>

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

GlowPrograms::GlowPrograms(SDL_GPUDevice* device) {
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    down = make_picture_pipeline(device, "glow, smaller", whole, make_shader(device, "glow, smaller", kDownFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), kGlowFormat);
    up = make_picture_pipeline(device, "glow, larger", whole, make_shader(device, "glow, larger", kUpFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), kGlowFormat, true);
}

void Glow::use(bool wanted, bool measured, PictureSize scene) {
    steps_ = {};  // first, as in resize(): two sets need not fit beside each other
    glows_ = wanted;
    if (!wanted && !measured) {
        return;
    }
    std::array<CardTexture, kSteps> made;  // if the card refuses one there are none at all, and nobody draws into half a set
    for (std::size_t i = 0; i < kSteps; ++i) {
        const int smaller = 4 << i;
        made[i] = make_texture(device_, "glow", kGlowFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, std::max(1, scene.width / smaller), std::max(1, scene.height / smaller));
    }
    steps_ = std::move(made);
}

void Glow::shrink(SDL_GPUCommandBuffer* buffer, const GlowPrograms& programs, SDL_GPUTexture* light, const CardSampler& mixing) {
    if (!steps_[0]) {
        return;
    }
    for (std::size_t i = 0; i < kSteps; ++i) {
        draw_picture(buffer, "glow, smaller", programs.down, i == 0 ? light : steps_[i - 1].get(), mixing, steps_[i].get());
    }
}

void Glow::spread(SDL_GPUCommandBuffer* buffer, const GlowPrograms& programs, const CardSampler& mixing) {
    if (picture() == nullptr) {
        return;
    }
    for (std::size_t i = kSteps - 1; i > 0; --i) {
        draw_picture(buffer, "glow, larger", programs.up, steps_[i].get(), mixing, steps_[i - 1].get(), true);
    }
}

}  // namespace engine
