#include "engine/card/card_eye.hpp"

#include <cmath>
#include <utility>

namespace engine {

namespace {

constexpr std::uint32_t kWholeVert[] =
#include "whole.vert.inc"
    ;
constexpr std::uint32_t kEyeFrag[] =
#include "eye.frag.inc"
    ;
constexpr auto kEyeFormat = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;  // with fewer digits it would stop short of the end of its way

}  // namespace

EyeProgram::EyeProgram(SDL_GPUDevice* device)
    : pipeline(make_picture_pipeline(device, "eye", make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {}),
                                     make_shader(device, "eye", kEyeFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 2, .uniforms = 1}), kEyeFormat)) {}

CardEye::CardEye(SDL_GPUDevice* device) : device_(device) {}

void CardEye::use(const std::optional<EyeRules>& eye) {
    if (eye && !kept_[0]) {
        std::array<CardTexture, 2> kept;
        for (CardTexture& one : kept) {
            one = make_texture(device_, "eye", kEyeFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, 1);
        }
        kept_ = std::move(kept);  // only now that there are both
    }
    if (eye && !eye_) {
        first_ = true;
    }
    eye_ = eye;
    ran_ = false;
}

void CardEye::run(SDL_GPUCommandBuffer* buffer, const EyeProgram& program, SDL_GPUTexture* small, float exposure, const CardSampler& nearest, const CardSampler& mixing) {
    const auto share = [&](float time) { return static_cast<float>(1 - std::exp(-seconds_ / static_cast<double>(time))); };
    const std::array<float, 8> numbers{exposure, eye_->usual, eye_->follows, eye_->narrowest, eye_->widest, share(eye_->opens_in), share(eye_->closes_in), first_ ? 1.0F : 0.0F};
    SDL_PushGPUFragmentUniformData(buffer, 0, numbers.data(), sizeof(numbers));
    const std::size_t next = 1 - now_;
    SDL_GPUColorTargetInfo target{};
    target.texture = kept_[next].get();
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;
    const RenderPass pass(buffer, "eye", target);
    SDL_BindGPUGraphicsPipeline(pass.get(), program.pipeline.get());
    const std::array<SDL_GPUTextureSamplerBinding, 2> read{{{small, mixing.get()}, {kept_[now_].get(), nearest.get()}}};
    SDL_BindGPUFragmentSamplers(pass.get(), 0, read.data(), 2);
    SDL_DrawGPUPrimitives(pass.get(), 3, 1, 0, 0);
    ran_ = true;
}

void CardEye::handed_in() {
    if (std::exchange(ran_, false)) {
        now_ = 1 - now_;
        first_ = false;
        seconds_ = 0;
    }
}

}  // namespace engine
