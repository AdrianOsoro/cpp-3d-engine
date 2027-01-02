// The painter's eye: opens in the dark and closes before what is bright (view/eye.hpp).
#pragma once

#include <array>
#include <optional>

#include "engine/card/painter_parts.hpp"
#include "engine/view/eye.hpp"

namespace engine {

struct EyeProgram {
    explicit EyeProgram(SDL_GPUDevice* device);
    CardPipeline pipeline;
};

class CardEye {  // of one view
public:
    explicit CardEye(SDL_GPUDevice* device);
    void use(const std::optional<EyeRules>& eye);  // nothing: the exposure stays what the day says
    bool used() const { return eye_.has_value(); }
    void forget() { first_ = true; }  // the next picture is seen as by one who has been there for long
    void let_pass(double seconds) { seconds_ += seconds; }
    void run(SDL_GPUCommandBuffer* buffer, const EyeProgram& program, SDL_GPUTexture* small, float exposure, const CardSampler& nearest, const CardSampler& mixing);
    void handed_in();
    SDL_GPUTexture* picture() const { return kept_[ran_ ? 1 - now_ : now_].get(); }  // after run(): one pixel; what the exposure is multiplied by

private:
    SDL_GPUDevice* device_;
    std::optional<EyeRules> eye_;
    std::array<CardTexture, 2> kept_;  // in turns
    std::size_t now_ = 0;             // that of the last picture that was handed in
    double seconds_ = 0;  // since the last picture
    bool first_ = true, ran_ = false;
};

}  // namespace engine
