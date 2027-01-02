// Models of things that move, on the graphics card: people, creatures, loose boxes. All that have the same model go in one call.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/card/named.hpp"
#include "engine/card/old_places.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/platform/painter.hpp"
#include "engine/render/panes.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/model.hpp"

namespace engine {

class Models {  // all that are kept, and the programs that draw them
public:
    struct Programs {
        CardPipeline solid, clear;
        CardPipeline moving;  // only for smoothing over time
    };
    // Its pipelines are made at once, so that no frame has to wait for them. `over_time`: see make_scene_pipeline().
    static Programs programs(SDL_GPUDevice* device, SDL_GPUSampleCount samples, bool over_time);
    Models(SDL_GPUDevice* device, SDL_GPUSampleCount samples) : device_(device), programs_(programs(device, samples, false)) {}
    void change(Programs& programs) { std::swap(programs_, programs); }

    ModelHandle keep(const BoxModel& model);
    void forget(ModelHandle model);
    struct Kept {
        CardBuffer buffer;  // see model.vert
        std::uint32_t boxes = 0, parts = 0, colours = 0, variants = 0;
        struct Glass {  // of one part
            std::uint32_t part;
            Caster ball;
            Vec3 low, high;
        };
        std::vector<Glass> glass;  // of the parts that have some
        std::vector<Caster> around;  // each part, as the model has it
    };
    const Kept* find(ModelHandle model) const { return kept_.find(model); }
    const Programs& programs() const { return programs_; }

private:
    SDL_GPUDevice* device_;
    Programs programs_;
    Handles<ModelHandle, Kept> kept_;
};

class ModelsInView {  // those that are placed in one view
public:
    ModelsInView(SDL_GPUDevice* device, const Models& all) : device_(device), all_(all), old_(device) {}

    void place(std::span<const ModelGroup> groups);  // the spans in them must stay until send()

    // For each picture, in this order. The world's FrameUniform is the first uniform of both stages, and what light.glsl reads is bound.
    // `before`: the picture before has to do with this one, see OldPlaces.
    void send(SDL_GPUCommandBuffer* buffer, const Camera& camera, bool before);
    void draw_solid(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass);   // while edges are smoothed over time only those that stand still
    void draw_moving(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass);  // and here the others. The third uniform is that of moved.glsl
    std::span<const PlacedPane> panes() const { return panes_; }  // those with glass, from far to near
    void draw_clear(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, std::size_t first, std::size_t count);  // the glass of some of them

    // Into a shadow map, whose own pipeline is bound. `shift`: from the map's middle to the eye. Returns how many triangles that were.
    std::size_t draw_shadows(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, Vec3 shift) const;
    // The same for a picture of depths as the eye sees them. Without what only throws a shadow.
    void draw_depths(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) const;
    bool any_in_view() const;
    std::span<const Caster> casters() const { return casters_; }  // of this picture, one for each part of a thing
    std::uint64_t content() const;                                // one number for all that was placed

    void handed_in() { old_.handed_in(); }
    const OldPlaces& old() const { return old_; }

    std::size_t triangles() const { return triangles_; }  // of the last picture
    std::size_t calls() const { return calls_; }

private:
    struct Shown {  // a group of this picture
        const Models::Kept* model;
        std::uint32_t first_placement, first_thing, things;
        bool only_shadow;
        bool moves;  // they say who they are, and somebody wants to know
    };
    // Returns how many triangles
    std::size_t draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass, const Shown& shown, std::uint32_t first, std::uint32_t count, bool clear, Vec3 shift = {}) const;

    SDL_GPUDevice* device_;
    const Models& all_;
    std::vector<ModelGroup> groups_;
    std::vector<Shown> shown_;
    std::vector<PlacedPane> panes_;
    std::vector<Caster> casters_;
    CardBuffer placements_, variants_;
    CardTransfer way_;
    OldPlaces old_;
    std::size_t placement_room_ = 0, thing_room_ = 0;
    std::size_t triangles_ = 0, calls_ = 0;
};

}  // namespace engine
