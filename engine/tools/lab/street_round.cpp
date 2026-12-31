#include "engine/tools/lab/street_round.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace lab {

using namespace engine;

namespace {

constexpr float kGardenWall = 2.1F;  // high
// Of the flags, the garden walls and what lies on them.
constexpr std::array<Surface, 3> kSurfaces{{{.red = 0.75F, .green = 0.75F, .blue = 0.78F, .rough = 0.9F}, {.red = 0.8F, .green = 0.75F, .blue = 0.7F, .rough = 0.95F}, {.rough = 0.85F}}};
constexpr std::array<Coverings::Layer, 3> kLayers{Coverings::stones, Coverings::bricks, Coverings::cut_stone};

}  // namespace

StreetRound::StreetRound(Painter& painter, rigid::World& world) : painter_(painter), coverings_(painter), house_(painter, coverings_) {
    constexpr int kInRow = 5;
    constexpr float kApart = 12.6F;
    struct Look {
        Vec3 walls;
        bool plastered;
    };
    constexpr std::array<Look, 7> kLooks{{{{1, 1, 1}, false}, {{0.95F, 0.92F, 0.84F}, true}, {{0.5F, 0.62F, 0.75F}, false}, {{0.62F, 0.7F, 0.72F}, true}, {{1.5F, 2.1F, 2.2F}, false}, {{0.95F, 0.78F, 0.55F}, true}, {{0.75F, 0.55F, 0.5F}, false}}};
    constexpr std::array<Vec3, 4> kDoors{{{0.02F, 0.09F, 0.07F}, {0.25F, 0.02F, 0.02F}, {0.02F, 0.04F, 0.14F}, {0.3F, 0.2F, 0.05F}}};
    const auto wall = [&](Place middle, Vec3 half, Quat turn) {
        rigid::Setup setup;
        setup.solid.half = half;
        setup.where = {middle, turn};
        setup.density = 0;
        world.add(setup);
    };
    for (int row = 0; row < 4; ++row) {
        const Quat turn = turn_about({0, 1, 0}, static_cast<float>(row) * std::numbers::pi_v<float> / 2);
        for (int i = 0; i < kInRow; ++i) {
            const auto number = static_cast<std::size_t>(row * kInRow + i);
            const Vec3 at{(static_cast<float>(i) - (kInRow - 1) / 2.0F) * kApart, kKerb, -kHalf};
            houses_.push_back({.at = {Place{} + turned(turn, at), turn}, .walls = kLooks[number * 3 % kLooks.size()].walls, .door = kDoors[number * 7 % kDoors.size()], .plastered = kLooks[number * 3 % kLooks.size()].plastered});
            wall(Place{} + turned(turn, at + Vec3{0, BrickHouse::kHigh / 2, -BrickHouse::kDeep / 2}), {BrickHouse::kWide / 2, BrickHouse::kHigh / 2, BrickHouse::kDeep / 2}, turn);
        }
        // Each row's pavement ends where that of the next begins.
        const Vec3 low{-kHalf, -0.2F, -kHalf - 0.2F}, high{kHalf - kPavement, kKerb, -kHalf + kPavement};
        beam(shapes_[kFlags], turned(turn, low), turned(turn, high));
        wall(Place{} + turned(turn, (low + high) * 0.5F), (high - low) * 0.5F, turn);
        // One garden wall for the whole row: where a house stands it lies within that.
        const Vec3 from{-kHalf, 0, -kHalf - 0.5F}, to{kHalf, kGardenWall, -kHalf - 0.27F}, over{0.04F, 0.09F, 0.04F};
        beam(shapes_[kWalls], from, to, turn);
        beam(shapes_[kCaps], {from.x, to.y, from.z - over.z}, to + over, turn);
        wall(Place{} + turned(turn, (from + to) * 0.5F), (to - from) * 0.5F, turn);
    }
    std::ranges::transform(shapes_, kept_.begin(), [&](const Shape& shape) { return painter_.keep_shape(shape); });
}

StreetRound::~StreetRound() {
    for (const ShapeHandle shape : kept_) {
        painter_.forget_shape(shape);
    }
}

void StreetRound::throw_light(BouncedLight& light) const {
    house_.throw_light(houses_, light);
    for (std::size_t i = 0; i < kStuffs; ++i) {
        const Vec3 picture = coverings_.colour(kLayers[i]);
        light.add(shapes_[i], {}, {kSurfaces[i].red * picture.x, kSurfaces[i].green * picture.y, kSurfaces[i].blue * picture.z});
    }
}

void StreetRound::show(Place eye, std::vector<ShapeGroup>& out) {
    house_.show(houses_, eye, out, true);
    for (std::size_t i = 0; i < kStuffs; ++i) {
        things_[i] = {placement(Transform{}, eye), kSurfaces[i]};
        out.push_back(coverings_.group(kept_[i], {&things_[i], 1}, kLayers[i]));
        out.back().surrounds = true;
    }
}

}  // namespace lab
