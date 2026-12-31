// A house as a game without blocks would have it, by a street. The house itself is brick_house.hpp.
#include <algorithm>
#include <array>
#include <numbers>
#include <vector>

#include "engine/tools/lab/brick_house.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;

namespace {

enum Stuff : std::size_t { kStone, kWood, kPavement, kRoad, kStuffs };

class HouseWithoutCells final : public Scene {
public:
    explicit HouseWithoutCells(Host& host) : painter_(host.painter()), coverings_(painter_), house_(painter_, coverings_) {
        std::ranges::transform(make_street(), kept_.begin(), [&](const Shape& shape) { return painter_.keep_shape(shape); });
    }
    ~HouseWithoutCells() override {
        painter_.place_shapes({});
        for (const ShapeHandle shape : kept_) {
            painter_.forget_shape(shape);
        }
    }
    HouseWithoutCells(const HouseWithoutCells&) = delete;
    HouseWithoutCells& operator=(const HouseWithoutCells&) = delete;

    View view() const override { return {{-7.5, 1.9, 13}, {0.4, 4.1, 0}}; }
    void step() override { ++steps_; }
    void draw(Picture& picture, double) override {
        constexpr std::array<BrickHouse::One, 1> kHere{};
        const Placement at = placement(Transform{}, picture.camera.eye);
        groups_.clear();
        house_.show(kHere, picture.camera.eye, groups_);
        for (std::size_t i = 0; i < kStuffs; ++i) {
            things_[i] = {at, kSurfaces[i]};
            groups_.push_back(coverings_.group(kept_[i], {&things_[i], 1}, kLayers[i]));
        }
        painter_.place_shapes(groups_);
    }
    std::uint64_t state() const override { return mix(kNothingYet, steps_); }

private:
    static constexpr std::array<Surface, kStuffs> kSurfaces{{{.rough = 0.85F},
                                                             {.red = 0.8F, .green = 0.7F, .blue = 0.6F, .rough = 0.7F},
                                                             {.red = 0.75F, .green = 0.75F, .blue = 0.78F, .rough = 0.9F},
                                                             {.red = 0.07F, .green = 0.07F, .blue = 0.075F, .rough = 0.95F}}};
    static constexpr std::array<Coverings::Layer, kStuffs> kLayers{Coverings::stones, Coverings::planks, Coverings::stones, Coverings::plain};

    static std::array<Shape, kStuffs> make_street() {
        constexpr float kWide = BrickHouse::kWide;
        std::array<Shape, kStuffs> shapes;
        beam(shapes[kPavement], {-30, -0.3F, -0.5F}, {30, 0, 3.4F}), beam(shapes[kStone], {-30, -0.3F, 3.4F}, {30, 0.01F, 3.6F});
        beam(shapes[kRoad], {-30, -0.4F, 3.6F}, {30, -0.13F, 16}), beam(shapes[kRoad], {-30, -0.4F, -30}, {30, -0.02F, -0.5F});
        for (int i = 0; i < 16; ++i) {  // a fence of planks beside the house
            const float x = kWide / 2 + 0.4F + static_cast<float>(i) * 0.25F;
            beam(shapes[kWood], {x, 0.005F, -0.4F}, {x + 1.7F, 0.245F, -0.35F}, turn_about({0, 0, 1}, std::numbers::pi_v<float> / 2), {x, 0, 0}, {static_cast<float>(i) * 0.7F, static_cast<float>(i) * 0.25F, 0});  // it lies along x until it is turned up
        }
        beam(shapes[kWood], {kWide / 2 + 0.1F, 1.72F, -0.44F}, {kWide / 2 + 4.35F, 1.79F, -0.31F});
        return shapes;
    }

    Painter& painter_;
    Coverings coverings_;
    BrickHouse house_;
    std::array<ShapeHandle, kStuffs> kept_{};
    std::array<ShapeThing, kStuffs> things_;
    std::vector<ShapeGroup> groups_;
    int steps_ = 0;
};

const SceneEntry kEntry{"House without cells", "A house for a game without blocks. Go near the wall: joints, stones and the roof catch the light, though they are flat. The glass mirrors the sky.",
                        [](Host& host) { return std::make_unique<HouseWithoutCells>(host); }};

}  // namespace

}  // namespace lab
