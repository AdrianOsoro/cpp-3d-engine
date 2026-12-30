#include "engine/card/occlusion.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kWholeVert[] =
#include "whole.vert.inc"
    ;
constexpr std::uint32_t kOcclusionFrag[] =
#include "occlusion.frag.inc"
    ;
constexpr std::uint32_t kDarkenFrag[] =
#include "darken.frag.inc"
    ;
constexpr auto kOpenFormat = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
constexpr float kAround = 2.5F;     // metres. What is farther away is not worth the looks
constexpr std::size_t kTurns = 64;  // pictures until the same lines come again

}  // namespace

Occlusion::Occlusion(SDL_GPUDevice* device) : device_(device) {
    const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
    looks_ = make_picture_pipeline(device, "occlusion", whole, make_shader(device, "occlusion", kOcclusionFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1, .uniforms = 1}), kOpenFormat);
    darkens_ = make_picture_pipeline(device, "occlusion, applied", whole, make_shader(device, "occlusion, applied", kDarkenFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 3}), kLightFormat);
}

void Occlusion::resize(PictureSize scene) {
    size_ = scene;
    open_.reset();  // first, as in Parts::resize()
    light_.reset();
    constexpr SDL_GPUTextureUsageFlags kDrawnAndRead = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    open_ = make_texture(device_, "what is open", kOpenFormat, kDrawnAndRead, scene.width, scene.height);
    light_ = make_texture(device_, "light with occlusion", kLightFormat, kDrawnAndRead, scene.width, scene.height);
}

SDL_GPUTexture* Occlusion::run(SDL_GPUCommandBuffer* buffer, const Camera& camera, std::array<float, 2> shift, SDL_GPUTexture* light, SDL_GPUTexture* depth, const CardSampler& nearest) {
    pictures_ = (pictures_ + 1) % kTurns;
    const float turn = static_cast<float>(pictures_) * 0.61803399F;  // the golden part: however many follow each other, they lie evenly
    const std::array<std::array<float, 4>, 3> looks{{{camera.half_width, camera.half_height, camera.nearest, kAround},
                                                    {static_cast<float>(size_.width), static_cast<float>(size_.height), shift[0], shift[1]},
                                                    {turn - static_cast<float>(static_cast<int>(turn)), 0, 0, 0}}};
    SDL_PushGPUFragmentUniformData(buffer, 0, looks.data(), sizeof(looks));
    draw_picture(buffer, "occlusion", looks_, depth, nearest, open_.get());
    SDL_GPUColorTargetInfo target{};
    target.texture = light_.get();
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.cycle = true;
    const RenderPass pass(buffer, "occlusion, applied", target);
    SDL_BindGPUGraphicsPipeline(pass.get(), darkens_.get());
    const std::array<SDL_GPUTextureSamplerBinding, 3> read{{{light, nearest.get()}, {depth, nearest.get()}, {open_.get(), nearest.get()}}};
    SDL_BindGPUFragmentSamplers(pass.get(), 0, read.data(), 3);
    SDL_DrawGPUPrimitives(pass.get(), 3, 1, 0, 0);
    return light_.get();
}

}  // namespace engine
