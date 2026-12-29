// Smooth edges out of many pictures instead of many samples (see shaders/smooth_time.frag). It keeps one picture of full size, and a
// new one may have fewer pixels: a change of the share throws nothing away.
#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "engine/card/enlarger.hpp"
#include "engine/card/parts.hpp"
#include "engine/view/camera.hpp"

namespace engine {

class TimeSmoother {
public:
    explicit TimeSmoother(SDL_GPUDevice* device);

    void resize(PictureSize full);  // of the finished picture. Forgets the pictures before if it is another one
    void forget() { before_.reset(); }
    // By which part of its pixels the next picture has to be drawn shifted, to the right and down: -0.5 to 0.5.
    std::array<float, 2> shift() const { return shift_; }
    // Before the next picture is drawn: chooses the shift.
    void begin(const Camera& camera, PictureSize scene);
    // `light` and `depth` were drawn with shift(). Gives light of full size, good until the next run().
    SDL_GPUTexture* run(SDL_GPUCommandBuffer* buffer, SDL_GPUTexture* light, SDL_GPUTexture* depth);

private:
    SDL_GPUDevice* device_;
    CardPipeline pipeline_;
    CardSampler mixing_, nearest_;
    std::array<CardTexture, 2> kept_;  // calmed colours of the picture before and of the new one, in turns
    CardTexture light_;                // the new one again as light
    std::size_t newest_ = 0, pictures_ = 0;
    PictureSize full_, scene_;
    std::array<float, 2> shift_{};
    Camera camera_;
    std::optional<Camera> before_;
};

}  // namespace engine
