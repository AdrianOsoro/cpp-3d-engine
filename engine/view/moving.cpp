#include "engine/view/moving.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr std::uint32_t kNotSeen = 0xffffffff;

// The things of a block lie one after another in all their kinds of data, so the first one's pointer leads to all.
struct BlockData {
    std::span<const Pose> poses;
    const Before* before;
    const Drives* drives;

    BlockData(Things& things, std::span<const Thing> who, std::span<const Pose> p) : poses(p), before(things.get<const Before>(who[0])), drives(things.get<const Drives>(who[0])) {}
    Pose pose(std::size_t i, float part) const { return before != nullptr ? between(before[i].pose, poses[i], part) : poses[i]; }
    Drives drive(std::size_t i, float part) const {
        if (drives == nullptr) {
            return {};
        }
        return before != nullptr ? between(before[i].drives, drives[i], part) : drives[i];
    }
};

}  // namespace

MovingModels::~MovingModels() {
    painter_.place_models({});
    for (const ModelHandle handle : handles_) {
        painter_.forget_model(handle);
    }
}

std::uint16_t MovingModels::add(BoxModel model) {
    if (models_.size() > 0xffff) {
        throw std::length_error("there are too many models");
    }
    handles_.push_back(painter_.keep_model(model));
    models_.push_back(std::move(model));
    return static_cast<std::uint16_t>(models_.size() - 1);
}

void MovingModels::show(Things& things, const Camera& camera, float part, const MovingRules& rules, Jobs& jobs) {
    places_.assign(things.count<Pose, Shown>(), kNotSeen);
    things.each_block<const Pose, const Shown>(jobs, [&](std::size_t first, std::span<const Thing> who, std::span<const Pose> poses, std::span<const Shown> shown) {
        const BlockData data(things, who, poses);
        for (std::size_t i = 0; i < who.size(); ++i) {
            if (shown[i].model >= models_.size()) {
                continue;
            }
            const float reach = models_[shown[i].model].reach;
            const Vec3 middle = data.pose(i, part).at - camera.eye, around{reach, reach, reach};
            const float squared = dot(middle, middle), depth = std::max(dot(middle, camera.forward), camera.nearest);
            if (static_cast<double>(squared) <= rules.farthest * rules.farthest && reach >= rules.smallest * depth * camera.half_width && camera.sees(middle - around, middle + around)) {
                places_[first + i] = shown[i].model;
            }
        }
    });

    // Where the parts of each model begin, and which thing is the how-manieth of its model.
    std::vector<std::uint32_t> counts(models_.size());
    for (std::uint32_t& place : places_) {
        if (place != kNotSeen) {
            place = counts[place]++;
        }
    }
    struct Start {
        std::size_t thing = 0, placement = 0;
    };
    std::vector<Start> starts(models_.size());
    Start sum;
    for (std::size_t m = 0; m < models_.size(); ++m) {
        starts[m] = sum;
        sum.thing += counts[m];
        sum.placement += counts[m] * models_[m].parts.size();
    }
    placements_.resize(sum.placement);
    variants_.resize(sum.thing);
    things.each_block<const Pose, const Shown>(jobs, [&](std::size_t first, std::span<const Thing> who, std::span<const Pose> poses, std::span<const Shown> shown) {
        const BlockData data(things, who, poses);
        for (std::size_t i = 0; i < who.size(); ++i) {
            const std::size_t place = places_[first + i];
            if (place == kNotSeen) {
                continue;
            }
            const BoxModel& model = models_[shown[i].model];
            const Start& start = starts[shown[i].model];
            variants_[start.thing + place] = static_cast<std::uint16_t>(shown[i].variant % model.variants);
            place_parts(model, data.pose(i, part), data.drive(i, part), camera.eye, std::span(placements_).subspan(start.placement + place * model.parts.size(), model.parts.size()));
        }
    });
    groups_.clear();
    for (std::size_t m = 0; m < models_.size(); ++m) {
        if (counts[m] > 0) {
            groups_.push_back({handles_[m], std::span(placements_).subspan(starts[m].placement, counts[m] * models_[m].parts.size()), std::span(variants_).subspan(starts[m].thing, counts[m])});
        }
    }
    painter_.place_models(groups_);
}

}  // namespace engine
