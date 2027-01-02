// The light that surfaces throw on each other (view/bounced_light.hpp), as a stack of pictures on the graphics card. Shaders read it with probes.glsl.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine/card/named.hpp"
#include "engine/card/parts.hpp"
#include "engine/view/bounced_light.hpp"

namespace engine {

class CardProbes {
public:
    explicit CardProbes(SDL_GPUDevice* device);  // there is always a picture, if only of a single point: programs want something to read

    void take(const LightProbes& light);  // if the card refuses, the light stays that was there
    void send(SDL_GPUCommandBuffer* buffer);
    void handed_in() { to_send_.clear(); }
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot) const;
    std::array<std::array<float, 4>, 4> frame(Place eye) const;  // probes_low, probes_size, wide_low and wide_size

private:
    static constexpr Uint32 kSides = 6;
    void make_picture(const std::array<Uint32, 3>& size);
    void note(const ProbeWalls* walls);

    SDL_GPUDevice* device_;
    CardSampler mixing_;
    CardTexture picture_;
    CardTransfer way_;
    ProbeBox box_{}, wide_{};  // their counts are 0 while there is no such light
    std::array<Uint32, 3> size_{};
    using Half = _Float16;  // as std::float16_t, which clang does not have
    std::vector<std::array<Half, 4>> walls_;  // as the picture has them; empty: nothing stands between the probes
    std::vector<Half> to_send_;  // four for each point
};

}  // namespace engine
