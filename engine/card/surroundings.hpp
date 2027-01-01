// A picture taken all around from one place, on the six sides of a cube: what smooth surfaces near it mirror of the things that the picture before does not
// show, such as those behind the eye. Shaders read it with surroundings.glsl.
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <utility>

#include "engine/card/named.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/platform/painter.hpp"
#include "engine/view/camera.hpp"

namespace engine {

class Surroundings {
public:
    explicit Surroundings(SDL_GPUDevice* device);
    void use(const std::optional<MirrorBox>& box);
    static CardPipeline mapped_program(SDL_GPUDevice* device);
    void take(CardPipeline&& mapped) { mapped_ = std::move(mapped); }
    SDL_GPUGraphicsPipeline* mapped() const { return mapped_.get(); }  // for shapes with maps; nothing before there are any
    // How many sides want to be drawn for this picture: all six at first, and then one after another, a new one for each frame, since things move and the light changes.
    std::size_t sides_due(bool new_frame) const { return !box_ ? 0 : !complete_ ? kSides : new_frame ? 1 : 0; }
    Camera next_side();  // and what it looks at
    // The pass into the side that next_side() has told, with its program bound.
    template <typename Draw>
    void take(SDL_GPUCommandBuffer* buffer, Draw&& draw) {
        const SDL_GPUColorTargetInfo target = target_of(side_);
        const SDL_GPUDepthStencilTargetInfo deep = depth_target();
        const RenderPass pass(buffer, "surroundings", target, &deep);
        SDL_BindGPUGraphicsPipeline(pass.get(), program_.get());
        draw(pass.get());
    }
    void finish(SDL_GPUCommandBuffer* buffer);  // after the sides of a picture: makes the smaller pictures, for what is rough
    void bind(SDL_GPURenderPass* pass, std::uint32_t slot) const;
    std::array<std::array<float, 4>, 3> frame(Place eye) const;  // around_low, around_high and around_at

private:
    static constexpr std::size_t kSides = 6;
    static constexpr int kWide = 256;
    SDL_GPUColorTargetInfo target_of(std::size_t side) const;
    SDL_GPUDepthStencilTargetInfo depth_target() const;

    SDL_GPUDevice* device_;
    CardPipeline program_, mapped_;
    CardSampler mixing_;
    CardTexture cube_, depth_;  // the first is a single point until somebody wants more
    std::optional<MirrorBox> box_;
    std::size_t side_ = kSides - 1;
    bool complete_ = false;
};

}  // namespace engine
