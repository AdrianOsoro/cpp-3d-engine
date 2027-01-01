// Smooth edges out of many pictures: see shaders/smooth_time.frag.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "engine/card/enlarger.hpp"
#include "engine/card/parts.hpp"
#include "engine/view/camera.hpp"

namespace engine {

struct SmoothPrograms {
    explicit SmoothPrograms(SDL_GPUDevice* device);
    CardPipeline pipeline;
    CardSampler nearest, mixing;
};

class TimeSmoother {  // of one view
public:
    explicit TimeSmoother(SDL_GPUDevice* device) : device_(device) {}

    void resize(PictureSize scene);
    void forget() { before_.reset(); }  // the pictures so far have nothing to do with the next one

    // For each picture, in this order. What is kept counts only once the card has taken the work: if that never happens the next picture
    // begins anew. `content` is a number for everything that this picture shows, so the same one twice means that nothing has changed.
    void open(const Camera& camera);
    const Camera* old_camera() const { return before_ ? &before_->camera : nullptr; }  // of the picture before, if that has to do with this one
    SDL_GPUTexture* smooth_before() const { return light_.get(); }  // what run() returned last time
    void begin(const Camera& camera, std::uint64_t content);
    std::array<float, 2> shift() const { return shift_; }  // by how many pixels this picture has to be shifted, to the right and down
    bool rests() const;  // all has stood still for so long that run() does nothing any more
    // Returns the smooth light. `moved`: see moved.glsl.
    SDL_GPUTexture* run(SDL_GPUCommandBuffer* buffer, const SmoothPrograms& programs, SDL_GPUTexture* light, SDL_GPUTexture* depth, SDL_GPUTexture* moved);
    void handed_in();

private:
    struct Drawn {
        Camera camera;
        std::uint64_t content = 0;
        int unchanged = 0;  // so many pictures before it were the same
    };

    SDL_GPUDevice* device_;
    PictureSize size_;
    std::array<CardTexture, 2> kept_;  // the last one, and the next one to be made from it
    CardTexture light_;
    std::size_t newest_ = 0, pictures_ = 0;
    std::optional<Drawn> before_;
    Drawn now_;
    bool open_ = false;  // a picture was begun and not handed in
    std::array<float, 2> shift_{};
};

}  // namespace engine
