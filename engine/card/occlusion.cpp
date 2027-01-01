#include "engine/card/occlusion.hpp"

#include <algorithm>

namespace engine {

namespace {

constexpr std::uint32_t kWholeVert[] =
#include "whole.vert.inc"
    ;
constexpr std::uint32_t kOcclusionFrag[] =
#include "occlusion.frag.inc"
    ;
constexpr std::uint32_t kDownFrag[] =
#include "depth_down.frag.inc"
    ;
constexpr std::uint32_t kDarkenFrag[] =
#include "darken.frag.inc"
    ;
constexpr auto kOpenFormat = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
constexpr auto kSmallerFormat = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
constexpr float kAround = 2.5F;     // metres. What is farther away is not worth the looks
constexpr std::size_t kTurns = 64;  // pictures until the same lines come again

}  // namespace

OcclusionPrograms::OcclusionPrograms(SDL_GPUDevice* device) {
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    shrinks = make_picture_pipeline(device, "depths, smaller", whole, make_shader(device, "depths, smaller", kDownFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}), kSmallerFormat);
    looks = make_picture_pipeline(device, "occlusion", whole, make_shader(device, "occlusion", kOcclusionFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 4, .uniforms = 1}), kOpenFormat);
    darkens = make_picture_pipeline(device, "occlusion, applied", whole, make_shader(device, "occlusion, applied", kDarkenFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 4}), kLightFormat);
}

void Occlusion::resize(PictureSize scene) {
    size_ = scene;
    ran_ = there_ = false;
    open_.reset();  // first, as in Parts::resize()
    light_.reset();
    for (Smaller& of_picture : smaller_) {
        std::ranges::for_each(of_picture, [](CardTexture& one) { one.reset(); });
    }
    constexpr SDL_GPUTextureUsageFlags kDrawnAndRead = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    open_ = make_texture(device_, "what is open", kOpenFormat, kDrawnAndRead, std::max(1, scene.width / 2), std::max(1, scene.height / 2));
    for (Smaller& of_picture : smaller_) {
        for (std::size_t i = 0; i < of_picture.size(); ++i) {
            of_picture[i] = make_texture(device_, "depths, smaller", kSmallerFormat, kDrawnAndRead, std::max(1, scene.width >> (i + 1)), std::max(1, scene.height >> (i + 1)));
        }
    }
    light_ = make_texture(device_, "light with occlusion", kLightFormat, kDrawnAndRead, scene.width, scene.height);
}

SDL_GPUTexture* Occlusion::run(SDL_GPUCommandBuffer* buffer, const OcclusionPrograms& programs, const Camera& camera, std::array<float, 2> shift, SDL_GPUTexture* light, SDL_GPUTexture* depth, const CardSampler& nearest) {
    ran_ = true;
    const float turn = static_cast<float>((pictures_ + 1) % kTurns) * 0.61803399F;  // the golden part: however many follow each other, they lie evenly
    const std::array<std::array<float, 4>, 3> looks{{{camera.half_width, camera.half_height, camera.nearest, kAround},
                                                    {static_cast<float>(size_.width), static_cast<float>(size_.height), shift[0], shift[1]},
                                                    {turn - static_cast<float>(static_cast<int>(turn)), 0, 0, 0}}};
    std::array<SDL_GPUTextureSamplerBinding, 5> depths{{{depth, nearest.get()}}};
    const Smaller& smaller = smaller_[at_];
    for (std::size_t i = 0; i < smaller.size(); ++i) {
        draw_picture(buffer, "depths, smaller", programs.shrinks, depths[i].texture, nearest, smaller[i].get());
        depths[i + 1] = {smaller[i].get(), nearest.get()};
    }
    SDL_GPUColorTargetInfo target{};
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.cycle = false;  // see draw_picture()
    {
        target.texture = open_.get();
        const RenderPass pass(buffer, "occlusion", target);
        SDL_BindGPUGraphicsPipeline(pass.get(), programs.looks.get());
        SDL_PushGPUFragmentUniformData(buffer, 0, looks.data(), sizeof(looks));
        SDL_BindGPUFragmentSamplers(pass.get(), 0, depths.data() + 1, depths.size() - 1);
        SDL_DrawGPUPrimitives(pass.get(), 3, 1, 0, 0);
    }
    target.texture = light_.get();
    const RenderPass pass(buffer, "occlusion, applied", target);
    SDL_BindGPUGraphicsPipeline(pass.get(), programs.darkens.get());
    const std::array<SDL_GPUTextureSamplerBinding, 4> read{{{light, nearest.get()}, {depth, nearest.get()}, {open_.get(), nearest.get()}, {smaller[0].get(), nearest.get()}}};
    SDL_BindGPUFragmentSamplers(pass.get(), 0, read.data(), read.size());
    SDL_DrawGPUPrimitives(pass.get(), 3, 1, 0, 0);
    return light_.get();
}

void Occlusion::look_again(SDL_GPUCommandBuffer* buffer, const OcclusionPrograms& programs, SDL_GPUTexture* depth, const CardSampler& nearest) {
    constexpr std::size_t kMirrored = 3;  // mirrors read the first and the third
    for (std::size_t i = 0; i < kMirrored; ++i) {
        draw_picture(buffer, "depths, smaller, with water", programs.shrinks, i == 0 ? depth : smaller_[at_][i - 1].get(), nearest, smaller_[at_][i].get());
    }
}

void Occlusion::handed_in() {
    if (ran_) {  // while the picture rests, the last one stays as well
        at_ = 1 - at_;
        pictures_ = (pictures_ + 1) % kTurns;
        there_ = true;
    }
    ran_ = false;
}

}  // namespace engine
