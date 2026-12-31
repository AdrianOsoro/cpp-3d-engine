// Four rows of houses round a square, with garden walls between them, for scenes without cells: something to drive between, and something for paint and glass to mirror.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "engine/rigid/world/world.hpp"
#include "engine/tools/lab/brick_house.hpp"

namespace lab {

class StreetRound {
public:
    static constexpr float kHalf = 36;      // from the middle to the walls of the houses
    static constexpr float kPavement = 3;   // so wide before them, and kKerb high
    static constexpr float kKerb = 0.12F;

    StreetRound(engine::Painter& painter, engine::rigid::World& world);
    ~StreetRound();
    StreetRound(const StreetRound&) = delete;
    StreetRound& operator=(const StreetRound&) = delete;

    void show(engine::Place eye, std::vector<engine::ShapeGroup>& out);  // see BrickHouse::show()
    void throw_light(engine::BouncedLight& light) const;

private:
    engine::Painter& painter_;
    Coverings coverings_;
    BrickHouse house_;
    std::vector<BrickHouse::One> houses_;
    enum Stuff : std::size_t { kFlags, kWalls, kCaps, kStuffs };
    std::array<engine::Shape, kStuffs> shapes_;
    std::array<engine::ShapeHandle, kStuffs> kept_{};
    std::array<engine::ShapeThing, kStuffs> things_{};
};

}  // namespace lab
