// How a car of rigid::small_car() looks: paint, glass, rubber and lamps, all of it formulas.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/draw/flat.hpp"
#include "engine/platform/screen.hpp"
#include "engine/rigid/vehicles/car.hpp"

namespace lab {

class CarLooks {
public:
    explicit CarLooks(engine::Painter& painter);
    ~CarLooks();
    CarLooks(const CarLooks&) = delete;
    CarLooks& operator=(const CarLooks&) = delete;

    void begin();
    // `wheels`: where Car::hub() puts them. `who`: see DrawItem::thing; it takes 16 numbers from there on.
    void draw(const engine::Camera& camera, const engine::Transform& body, std::span<const engine::Transform> wheels, engine::Colour paint, bool brakes, std::uint64_t who);
    std::vector<engine::ShapeGroup> groups() const;  // valid until the next begin()

private:
    enum Part : std::size_t { kPaint, kGlass, kDark, kChrome, kFrontLamps, kRearLamps, kTyre, kRim, kParts };
    struct Kept {
        engine::ShapeHandle shape{};
        std::vector<engine::ShapeThing> things;
        std::vector<std::uint64_t> who;
    };
    engine::Painter& painter_;
    std::array<Kept, kParts> parts_;
};

}  // namespace lab
