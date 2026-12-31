#include "engine/card/enlarger.hpp"

#include <array>

#include "engine/card/painter_parts.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kWholeVert[] =
#include "whole.vert.inc"
    ;
constexpr std::uint32_t kEnlargeFrag[] =
#include "fsr1_enlarge.frag.inc"
    ;
constexpr std::uint32_t kSharpenFrag[] =
#include "fsr1_sharpen.frag.inc"
    ;

// Every new pixel is a mix of the four nearest old ones. Soft, but as cheap as can be: what others are measured against.
class Linear : public Enlarger {
public:
    void resize(PictureSize from, PictureSize to) override {
        from_ = from;
        to_ = to;
    }
    void run(SDL_GPUCommandBuffer* buffer, SDL_GPUTexture* from, SDL_GPUTexture* to) override {
        SDL_GPUBlitInfo info{};
        info.source.texture = from;
        info.source.w = static_cast<Uint32>(from_.width);
        info.source.h = static_cast<Uint32>(from_.height);
        info.destination.texture = to;
        info.destination.w = static_cast<Uint32>(to_.width);
        info.destination.h = static_cast<Uint32>(to_.height);
        info.load_op = SDL_GPU_LOADOP_DONT_CARE;
        info.filter = SDL_GPU_FILTER_LINEAR;
        info.cycle = false;  // see draw_picture()
        blit(buffer, "enlarge by mixing", info);
    }

private:
    PictureSize from_, to_;
};

class Fsr1 : public Enlarger {
public:
    explicit Fsr1(SDL_GPUDevice* device) : device_(device) {
        const CardShader whole = make_shader(device, "whole picture", kWholeVert, SDL_GPU_SHADERSTAGE_VERTEX, {});
        enlarge_ = make_picture_pipeline(device, "FSR 1: enlarge", whole, make_shader(device, "FSR 1: enlarge", kEnlargeFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1, .uniforms = 1}), kFinePictureFormat);
        sharpen_ = make_picture_pipeline(device, "FSR 1: sharpen", whole, make_shader(device, "FSR 1: sharpen", kSharpenFrag, SDL_GPU_SHADERSTAGE_FRAGMENT, {.samplers = 1}));
        SDL_GPUSamplerCreateInfo info{};
        info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        to_the_edge_ = make_sampler(device, "mixing up to the edge", info);
    }
    void resize(PictureSize from, PictureSize to) override {
        sizes_ = {static_cast<float>(from.width), static_cast<float>(from.height), static_cast<float>(to.width), static_cast<float>(to.height)};
        soft_.reset();
        soft_ = make_texture(device_, "enlarged, not yet sharpened", kFinePictureFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, to.width, to.height);
    }
    void run(SDL_GPUCommandBuffer* buffer, SDL_GPUTexture* from, SDL_GPUTexture* to) override {
        SDL_PushGPUFragmentUniformData(buffer, 0, sizes_.data(), sizeof(sizes_));
        draw_picture(buffer, "FSR 1: enlarge", enlarge_, from, to_the_edge_, soft_.get());
        draw_picture(buffer, "FSR 1: sharpen", sharpen_, soft_.get(), to_the_edge_, to);
    }

private:
    SDL_GPUDevice* device_;
    CardPipeline enlarge_, sharpen_;
    CardSampler to_the_edge_;
    CardTexture soft_;  // large already, but not sharpened
    std::array<float, 4> sizes_{};
};

}  // namespace

std::unique_ptr<Enlarger> make_enlarger(Enlarge how, SDL_GPUDevice* device) {
    if (how == Enlarge::linear) {
        return std::make_unique<Linear>();
    }
    return std::make_unique<Fsr1>(device);
}

}  // namespace engine
