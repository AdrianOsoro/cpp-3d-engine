// One model of a car: how it looks, near and from afar, and what the physics has to know of it.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "engine/rigid/car.hpp"
#include "engine/view/shown_model.hpp"

namespace lab {

// The text that scripts/prepare_car.py writes. Places are from the middle between the axles, on the road; x right, y up, z back.
struct CarFacts {
    engine::Vec3 low, high;  // the box round the body
    std::array<engine::rigid::WheelPlan, 4> wheels;
    float mass = 0;  // kilos
};
CarFacts read_car_facts(const std::string& text);  // throws std::runtime_error if something is missing or cannot be

class CarModel {
public:
    CarModel(engine::Painter& painter, const std::filesystem::path& folder);

    // Two solids that hold together, the cabin on the lower half, and four wheels.
    engine::rigid::Car put(engine::rigid::World& world, const engine::Transform& on_road) const;
    // Where its middle on the road is when the car lies so, see Car::stands().
    engine::Transform on_road(const engine::Transform& stands) const;

    void begin();
    void add(const engine::Camera& camera, const engine::Transform& stands, std::span<const engine::Transform> hubs, std::uint64_t who);  // takes 5 numbers from there on
    void show(std::vector<engine::ShapeGroup>& out);  // see ShownModel::show()

    const CarFacts& facts() const { return facts_; }
    float length() const { return facts_.high.z - facts_.low.z; }

private:
    struct Part {
        std::array<std::unique_ptr<engine::ShownModel>, 2> looks;  // near, far
        std::array<std::vector<engine::Placement>, 2> places;
        std::array<std::vector<std::uint64_t>, 2> who;
    };
    engine::Vec3 weight_at() const;  // the common middle of both solids
    std::array<engine::rigid::Setup, 2> solids() const;
    CarFacts facts_;
    std::array<Part, 5> parts_;  // the body, and the wheels
};

}  // namespace lab
