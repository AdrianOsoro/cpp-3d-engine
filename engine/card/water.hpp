// Water on the graphics card: what a game says of it is in view/water.hpp, how it looks in shaders/water.glsl. Here is what that needs: the
// map of the waves, and for each picture the depth of what lies behind the water.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/card/enlarger.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/render/panes.hpp"
#include "engine/view/water.hpp"

namespace engine {

struct WaterPrograms {
    CardPipeline cells, surfaces;
};

class Waters {  // what all views have in common: the sorts of water, the map of their waves, and the programs
public:
    explicit Waters(SDL_GPUDevice* device) : device_(device) {}  // without any water nothing is kept on the card
    Waters(SDL_GPUDevice* device, std::span<const Water> waters, SDL_GPUSampleCount samples, bool over_time);  // `over_time`: see make_scene_pipeline()

    WaterPrograms programs(SDL_GPUSampleCount samples, bool over_time) const;  // none without any water
    void change(WaterPrograms& programs) { std::swap(programs_, programs); }
    void call_them(std::span<const Water> waters) { waters_.assign(waters.begin(), waters.end()); }  // others, of which there are some
    bool any() const { return !waters_.empty(); }
    CardTexture bed_picture(PictureSize scene) const;  // for the depth of what lies behind the water of a view

private:
    friend class WatersInView;
    SDL_GPUDevice* device_;
    std::vector<Water> waters_;
    WaterPrograms programs_;
    CardPipeline bed_, bed_of_shapes_, bed_of_models_;
    CardSampler nearest_, repeating_;
    CardTexture wave_map_;
};

std::pair<Vec3, Vec3> box_of(const WaterSurface& surface, Place eye);  // its lowest and its highest corner, from the eye

class WatersInView {
public:
    std::uint64_t content() const;  // one number for the water that is in view and its waves. Right after list()
    void take_beds(CardTexture picture) { beds_ = std::move(picture); }  // from bed_picture(); nothing while there is no water
    void lay(std::span<const WaterSurface> surfaces, double seconds);

    // For each picture, in this order. Where no water is in view, none of them asks anything of the card.
    void list(const CardParts& parts, const Camera& camera, std::span<const DrawItem> items);
    std::span<const CardParts::Command> commands() const { return commands_; }  // they go to the card with those of the land
    // Before the picture is begun. `first_command`: where commands() begins on the card. The vertex programs know the frame already.
    void draw_beds(SDL_GPUCommandBuffer* buffer, const CardParts& parts, const CardView& view, Place eye, std::uint32_t first_command);
    std::size_t of_cells() const { return of_cells_; }  // so many of commands(), the first ones; they come from far to near
    std::span<const WaterSurface> surfaces() const { return seen_; }
    std::size_t bed_triangles() const { return bed_triangles_; }  // of shapes, in the picture of the beds
    bool any_in_view() const { return of_cells_ > 0 || !seen_.empty(); }
    // Within the picture, after everything that hides something: first begin(), then some of that kind. Returns how many calls it took.
    void begin(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const CardParts& parts, const CardView& view, Place eye, PaneKind kind) const;
    std::size_t draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const CardParts& parts, const CardView& view, Place eye, const Pane& water) const;

private:
    using Command = CardParts::Command;
    using Run = CardParts::Run;
    void find_beds(const CardParts& parts, std::span<const DrawItem> items, double whole);
    void tell(SDL_GPUCommandBuffer* buffer, const Waters& all, Place eye, float ends_at) const;
    void run(SDL_GPURenderPass* pass, const CardParts& parts, const CardView& view, std::span<const Run> runs) const;

    bool may_hold(const Caster& ball, Place eye) const;  // whether some of what is in it may be seen through water

    bool bed_seen_ = false;  // in this picture something lies behind the water
    CardTexture beds_;

    std::vector<WaterSurface> laid_, seen_;
    double seconds_ = 0;
    float beds_end_ = 0;  // metres to the nearest water that has no bed, see list()
    std::uint32_t first_command_ = 0;
    std::size_t bed_triangles_ = 0;
    // Kept so that no memory is asked for in each picture.
    std::vector<Command> commands_;
    std::size_t of_cells_ = 0;
    std::vector<Run> bed_runs_;
    std::vector<Int3> with_bed_;  // sections in or beside which finely drawn water lies
    std::vector<std::vector<Command>> sorted_;  // beds, by block
};

}  // namespace engine
