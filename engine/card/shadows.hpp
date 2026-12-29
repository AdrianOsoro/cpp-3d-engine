// The shadows of the sun on the graphics card. Where the maps lie and when each is drawn anew is said in view/sun_view.hpp;
// here they are drawn, and handed to the programs that light the land (shaders/shadow.glsl).
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/card/painter_parts.hpp"
#include "engine/view/sun_view.hpp"

namespace engine {

class Shadows {
public:
    explicit Shadows(SDL_GPUDevice* device);  // makes its pipelines at once, so that no frame has to wait for them

    void use(ShadowQuality quality);
    double coarse_casters_within() const;
    void throw_from(const CardPainter::Parts& parts, std::span<const DrawItem> casters, std::span<const DrawItem> coarser);

    void draw(SDL_GPUCommandBuffer* buffer, CardPainter::Parts& parts, Place eye);  // those maps whose turn it is
    void tell_where(SDL_GPUCommandBuffer* buffer, Place eye) const;                 // to the programs that light the land
    void bind(SDL_GPURenderPass* pass) const;

private:
    using Command = CardPainter::Parts::Command;
    using PlaceOfSection = CardPainter::Parts::PlaceOfSection;
    struct Caster {
        DrawItem item;
        std::uint32_t number;  // of its mesh: a handle may have got another one
    };
    struct Run {
        std::uint32_t block, first, count;
        bool cut_out;
    };
    struct Job {  // one map to be drawn in this frame
        SunTurn turn;
        std::size_t runs_from, runs_to;
    };

    bool list_casters(const CardPainter::Parts& parts, const SunTurn& turn);  // false if nothing has changed
    void send_lists(SDL_GPUCommandBuffer* buffer);
    void draw_map(SDL_GPUCommandBuffer* buffer, const CardPainter::Parts& parts, const Job& job) const;

    SDL_GPUDevice* device_;
    SunAxes axes_{kToSun};
    std::uint8_t lit_sides_ = 0;  // a bit for each Side that faces the sun
    ShadowQuality quality_ = ShadowQuality::off;
    SunRules rules_;
    SunTurns turns_;
    CardPipeline solid_, cut_out_;
    CardSampler sampler_;
    CardTexture maps_;
    std::array<std::uint64_t, kMostSunMaps> drawn_from_{};  // one number for all that threw shadows into each map

    std::vector<Caster> casters_, coarser_;
    // For the maps of this frame, and kept so that no memory is asked for in each.
    std::vector<PlaceOfSection> places_;
    std::vector<Command> commands_;
    std::vector<Run> runs_;
    std::vector<Job> jobs_;
    std::vector<std::vector<Command>> sorted_;  // by block, first the solid ones, then the cut-out ones
    CardBuffer place_buffer_, command_buffer_;
    std::size_t place_room_ = 0, command_room_ = 0;
    CardTransfer way_;
    std::uint32_t way_room_ = 0;
};

}  // namespace engine
