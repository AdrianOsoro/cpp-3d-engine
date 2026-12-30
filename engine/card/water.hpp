// Water on the graphics card: what a game says of it is in view/water.hpp, how it looks in shaders/water.glsl. Here is what that needs: the
// map of the waves, a small copy of the clouds to mirror, and for each picture the depth of what lies behind the water.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/view/water.hpp"

namespace engine {

class Waters {
public:
    explicit Waters(SDL_GPUDevice* device) : device_(device) {}

    // Without any water nothing is kept on the card. If the card refuses, all stays as it was. `over_time`: see make_scene_pipeline().
    void use(std::span<const Water> waters, SDL_GPUSampleCount samples, bool over_time, PictureSize scene);
    struct Programs {
        CardPipeline cells, surfaces;
    };
    Programs programs(SDL_GPUSampleCount samples, bool over_time) const;  // none without any water
    void change(Programs& programs) { std::swap(programs_, programs); }
    std::uint64_t content() const;  // one number for the water that is in view and its waves. Right after list()
    bool any() const { return !waters_.empty(); }
    void resize(PictureSize scene);
    void lay(std::span<const WaterSurface> surfaces, double seconds);

    // For each picture, in this order. Where no water is in view, none of them asks anything of the card.
    void list(const CardPainter::Parts& parts, const Camera& camera, std::span<const DrawItem> items);
    std::span<const CardPainter::Parts::Command> commands() const { return commands_; }  // they go to the card with those of the land
    // Before the picture is begun. `first_command`: where commands() begins on the card. The vertex programs know the frame already.
    void draw_beds(SDL_GPUCommandBuffer* buffer, const CardPainter::Parts& parts, std::uint32_t first_command);
    // Within the picture, after everything that hides something. Returns how many calls it took.
    std::size_t draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const CardPainter::Parts& parts, Place eye);
    void handed_in() { copied_ = copying_; }

private:
    using Command = CardPainter::Parts::Command;
    using Run = CardPainter::Parts::Run;
    void copy_clouds(SDL_GPUCommandBuffer* buffer, const CardPainter::Parts& parts);
    void find_beds(const CardPainter::Parts& parts, std::span<const DrawItem> items, double whole);
    void tell(SDL_GPUCommandBuffer* buffer, Place eye, float ends_at) const;
    void run(SDL_GPURenderPass* pass, const CardPainter::Parts& parts, std::span<const Run> runs) const;

    SDL_GPUDevice* device_;
    std::vector<Water> waters_;
    Programs programs_;
    CardPipeline bed_, shrink_;
    CardSampler nearest_, smaller_, repeating_;
    CardTexture wave_map_, clouds_, beds_;
    std::uint64_t copied_ = 0, copying_ = 0;  // which cloud map lies in clouds_, see Parts::cloud_maps

    std::vector<WaterSurface> laid_, seen_;
    double seconds_ = 0;
    float beds_end_ = 0;  // metres to the nearest water that has no bed, see list()
    std::uint32_t first_command_ = 0;
    // Kept so that no memory is asked for in each picture.
    std::vector<Command> commands_;
    std::vector<Run> water_runs_, bed_runs_;
    std::vector<Int3> with_bed_;  // sections in or beside which finely drawn water lies
    std::vector<std::vector<Command>> sorted_;  // beds, by block
};

}  // namespace engine
