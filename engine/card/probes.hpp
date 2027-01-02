// The light that surfaces throw on each other (view/bounced_light.hpp), as a stack of pictures on the graphics card. Shaders read it with probes.glsl.
#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "engine/card/named.hpp"
#include "engine/card/parts.hpp"
#include "engine/view/light_probes.hpp"
#include "engine/view/probe_picture.hpp"

namespace engine {

class CardProbes {
public:
    explicit CardProbes(SDL_GPUDevice* device);  // there is always a picture, if only of a single point: programs want something to read

    void take(const LightProbes& light);  // if the card refuses, the light stays that was there
    void send(SDL_GPUCommandBuffer* buffer);
    void handed_in() { to_send_ = nullptr; }
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot) const;
    std::array<std::array<float, 4>, 4> frame(Place eye) const;  // probes_low, probes_size, wide_low and wide_size

private:
    void make_picture(const std::array<Uint32, 3>& size);

    SDL_GPUDevice* device_;
    CardSampler mixing_;
    CardTexture picture_;
    CardTransfer way_;
    ProbeBox box_{}, wide_{};  // their counts are 0 while there is no such light
    std::array<Uint32, 3> size_{};
    std::shared_ptr<const ProbePicture> to_send_;  // none: the card has it already
};

}  // namespace engine
