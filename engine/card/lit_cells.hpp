// The light of the cells (view/lit_cells.hpp) as a stack of pictures on the graphics card, one for each step along z.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine/card/named.hpp"
#include "engine/card/parts.hpp"
#include "engine/view/lit_cells.hpp"

namespace engine {

class CardLitCells {
public:
    // Every program that lights something reads the picture, so there is always one, if only of a single cell.
    explicit CardLitCells(SDL_GPUDevice* device);

    void take(const LitCellsNews& news);
    void send(SDL_GPUCommandBuffer* buffer);
    void handed_in() { waiting_.clear(), to_send_.clear(); }
    void bind(SDL_GPURenderPass* pass) const;  // to the fourth place for pictures of the fragment programs
    // For FrameUniform: where the box begins, from the eye, and 1 if there is one; how the picture is turned round in it; the light of what glows.
    std::array<std::array<float, 4>, 3> frame(Place eye) const;

private:
    void make_picture(Int3 cells);

    SDL_GPUDevice* device_;
    CardSampler round_;  // beyond an edge it goes on at the other
    CardTexture picture_;
    CardTransfer way_;
    std::size_t room_ = 0;
    Int3 low_{}, cells_{};
    Vec3 glow_{};
    std::vector<Int3> waiting_;          // the corners of sections that have to be sent
    std::vector<LitTexels> to_send_;
};

}  // namespace engine
