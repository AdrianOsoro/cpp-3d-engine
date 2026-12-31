// One model of a car: how it looks, near and from afar, and what the physics has to know of it.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "engine/rigid/vehicles/car.hpp"
#include "engine/tools/lab/car_facts.hpp"
#include "engine/view/shown_model.hpp"

namespace lab {

class CarModel {
public:
    CarModel(engine::Painter& painter, const std::filesystem::path& folder);

    // Two solids that hold together, the cabin on the lower half, and four wheels.
    engine::rigid::Car put(engine::rigid::World& world, const engine::Transform& on_road) const;
    // Where its middle on the road is when the car lies so, see Car::stands().
    engine::Transform on_road(const engine::Transform& stands) const;

    void begin();
    void add(const engine::Camera& camera, const engine::Transform& stands, std::span<const engine::Transform> hubs, std::uint64_t who, const std::optional<engine::Vec3>& paint = {});  // takes 5 numbers from there on. `paint`: in linear light, or as its file has it
    void show(std::vector<engine::ShapeGroup>& out);  // see ShownModel::show()

    const CarFacts& facts() const { return facts_; }
    float length() const { return facts_.high.z - facts_.low.z; }

private:
    struct Part {
        std::array<std::unique_ptr<engine::ShownModel>, 2> looks;  // near, far
        std::array<std::vector<engine::Placement>, 2> places;
        std::array<std::vector<std::uint64_t>, 2> who;
        std::array<std::vector<std::optional<engine::Surface>>, 2> paints;
    };
    engine::Vec3 weight_at() const;  // the common middle of both solids
    std::array<engine::rigid::Setup, 2> solids() const;
    CarFacts facts_;
    std::array<Part, 5> parts_;  // the body, and the wheels
};

}  // namespace lab
