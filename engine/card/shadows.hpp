// The shadows of the sun on the graphics card. Where the maps lie and when each is drawn anew is said in view/sun_view.hpp;
// here they are drawn, and handed to the programs that light the land (shaders/shadow.glsl).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "engine/card/painter_parts.hpp"
#include "engine/view/sun_view.hpp"

namespace engine {

class Shadows {
public:
    explicit Shadows(SDL_GPUDevice* device);  // makes its pipelines at once, so that no frame has to wait for them

    void use(ShadowQuality quality);  // if the card refuses, all stays as it was
    ShadowQuality quality() const { return quality_; }
    double coarse_casters_within(Vec3 to_sun) const;
    void throw_from(std::span<const DrawItem> casters, std::span<const DrawItem> coarser);

    // For each picture, in this order. A map is used for many pictures, so it counts as drawn only once the card has taken the work. If
    // an error comes before handing_in(), nothing has happened to the maps; if it comes after, nobody knows, and they are drawn anew.
    void draw(SDL_GPUCommandBuffer* buffer, CardPainter::Parts& parts, Place eye);  // those maps whose turn it is
    void tell_where(SDL_GPUCommandBuffer* buffer, Place eye) const;                 // to the programs that light the land
    void bind(SDL_GPURenderPass* pass) const;                                       // as their second picture
    void handing_in();
    void handed_in();

private:
    using Command = CardPainter::Parts::Command;
    using PlaceOfSection = CardPainter::Parts::PlaceOfSection;
    struct Run {
        std::uint32_t block, first, count;
        bool cut_out;
    };
    struct Job {  // one map to be drawn in this frame
        SunTurn turn;
        std::uint64_t casters;  // one number for all that throw shadows into it
        std::size_t runs_from, runs_to;
    };

    std::optional<std::uint64_t> list_casters(const CardPainter::Parts& parts, const SunTurn& turn);  // see Job; nothing if they are those of the map as it is
    void send_lists(SDL_GPUCommandBuffer* buffer);
    void draw_map(SDL_GPUCommandBuffer* buffer, const CardPainter::Parts& parts, const Job& job) const;

    SDL_GPUDevice* device_;
    ShadowQuality quality_ = ShadowQuality::off;
    SunRules rules_;
    SunTurns turns_, coming_;  // the maps as they are, and as they will be with the picture that is being made
    CardPipeline solid_, cut_out_;
    CardSampler sampler_;
    CardTexture maps_;
    std::array<std::uint64_t, kMostSunMaps> drawn_from_{};  // see Job

    std::vector<DrawItem> casters_, coarser_;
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
