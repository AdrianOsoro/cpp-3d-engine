// Smoke, fire and sparks on the graphics card: view/puff.hpp. They hide nothing and lie over all else, from far to near.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/card/painter_parts.hpp"
#include "engine/view/puff.hpp"

namespace engine {

struct PuffPrograms {  // nothing is made before the first puff is seen
    void make_ready(SDL_GPUDevice* device, SDL_GPUSampleCount samples, bool over_time);
    CardPipeline pipeline;
    SDL_GPUSampleCount made_for = SDL_GPU_SAMPLECOUNT_1;
    bool made_over_time = false;
    CardTexture noise;
    CardSampler repeating;
};

class Puffs {  // of one view
public:
    explicit Puffs(SDL_GPUDevice* device) : device_(device) {}

    void place(std::span<const Puff> puffs) { given_ = puffs; }  // looked at when a picture is drawn
    // Nothing is made on the card before the first puff is seen. `over_time`: they are drawn after the scene, whose depths can be read then, and
    // end softly where they meet something. Otherwise they are part of the scene, and end there with an edge.
    void send(SDL_GPUCommandBuffer* buffer, PuffPrograms& programs, const Camera& camera, SDL_GPUSampleCount samples, bool over_time);
    std::uint64_t content() const;

    void remember(const FrameUniform& leaning, const FrameUniform& straight) { leaning_ = leaning, straight_ = straight; }  // of this picture
    void draw_in_scene(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const CardPainter::Parts& parts, const CardPainter::ViewState& view, Place eye) const;
    void draw_after(SDL_GPUCommandBuffer* buffer, const CardPainter::Parts& parts, const CardPainter::ViewState& view, Place eye, SDL_GPUTexture* light) const;

private:
    struct OnCard {  // as in puff.glsl
        std::array<float, 4> place, streak, colour, shape;
    };
    void draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const CardPainter::Parts& parts, const CardPainter::ViewState& view, Place eye, SDL_GPUTexture* depths) const;

    SDL_GPUDevice* device_;
    std::span<const Puff> given_;
    CardBuffer buffer_;
    CardTransfer way_;
    std::size_t room_ = 0;  // puffs
    std::vector<OnCard> seen_;
    std::vector<std::pair<float, std::uint32_t>> order_;
    FrameUniform leaning_{}, straight_{};
};

}  // namespace engine
