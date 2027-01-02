// From things to pictures: finds which things are in view, works out where their parts are between two steps, and gives them
// to the painter, all of one model together.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/platform/painter.hpp"
#include "engine/things/things.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/model.hpp"

namespace engine {

struct MovingRules {
    double farthest = 2000;     // metres
    float smallest = 0.0015F;   // of the picture's width: what would look smaller than this is left out
    double shadows = 0;         // metres: what is so near and not in the picture is given to the painter too, for its shadow. 0 if there are none
};

class MovingModels {
public:
    explicit MovingModels(Painter& painter) : painter_(painter) {}
    ~MovingModels();
    MovingModels(const MovingModels&) = delete;
    MovingModels& operator=(const MovingModels&) = delete;

    // The number for Shown::model.
    std::uint16_t add(BoxModel model);
    const BoxModel& model(std::uint16_t number) const { return models_.at(number); }

    // Before each picture. `part` says how far it lies between the last two steps (FixedSteps::share). Shows all things that
    // have a Pose and a Shown; with a Before they move smoothly, with Drives their parts move.
    void show(Things& things, const Camera& camera, float part, const MovingRules& rules, Jobs& jobs);

    // What the last show() gave the painter, one group for each model that is in view, then those that only throw shadows.
    std::span<const ModelGroup> groups() const { return groups_; }
    std::size_t in_view() const { return in_view_; }

private:
    Painter& painter_;
    std::vector<BoxModel> models_;
    std::vector<ModelHandle> handles_;
    std::vector<std::uint32_t> places_;  // of each thing: first its model (counted on after the last one if only its shadow is wanted), then its place among all of that model
    std::vector<std::uint8_t> only_shadow_;  // of each thing
    std::vector<Placement> placements_;
    std::vector<std::uint16_t> variants_;
    std::vector<std::uint64_t> who_;  // for a painter that smooths edges over time
    std::vector<ModelGroup> groups_;
    std::size_t in_view_ = 0;
};

}  // namespace engine
