// What things are made of: balls from rough to smooth, and from plastic to metal, in the sun and under the sky.
#include <array>
#include <cmath>
#include <vector>

#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"

namespace lab {

using namespace engine;

namespace {

class MaterialBalls final : public Scene {
public:
    explicit MaterialBalls(Host& host) : painter_(host.painter()), yard_(host), ball_(painter_.keep_shape(ball(96))) {
        yard_.fill({-9, -1, -7}, {8, -1, 6}, Yard::stone);
        yard_.finish();
        struct Row {
            float red, green, blue;
        };
        // Plastic in front, then gold, and behind them five steps from plastic to metal in one row.
        constexpr std::array<Row, 2> kRows{{{0.55F, 0.03F, 0.02F}, {1.0F, 0.71F, 0.29F}}};
        for (std::size_t row = 0; row < 2; ++row) {
            for (int i = 0; i < kAcross; ++i) {
                const float rough = 1 - static_cast<float>(i) / (kAcross - 1);
                put({-6.6 + 2.2 * i, 0.9, 4 - 3.5 * static_cast<double>(row)}, {.red = kRows[row].red, .green = kRows[row].green, .blue = kRows[row].blue, .rough = rough, .metal = static_cast<float>(row)});
            }
        }
        for (int i = 0; i < kAcross; ++i) {
            put({-6.6 + 2.2 * i, 0.9, -3}, {.red = 0.56F, .green = 0.57F, .blue = 0.58F, .rough = 0.3F, .metal = static_cast<float>(i) / (kAcross - 1)});
        }
    }
    ~MaterialBalls() override {
        painter_.place_shapes({});
        painter_.forget_shape(ball_);
    }

    View view() const override { return {{0, 7.5, 14}, {0, 0.6, 0}}; }
    void step() override {}
    void draw(Picture& picture, double) override {
        yard_.draw(picture);
        for (std::size_t i = 0; i < where_.size(); ++i) {
            things_[i].at = sized(placement({where_[i], {}}, picture.camera.eye), {0.9F, 0.9F, 0.9F});
        }
        groups_[0] = {ball_, things_};
        painter_.place_shapes(groups_);
    }
    void knobs(Knobs& knobs) override {
        knobs.heading("The red ball in the middle");
        Surface& one = things_[kAcross / 2].surface;
        knobs.colour("colour", one.red, one.green, one.blue);
        knobs.slide("rough", one.rough, 0, 1);
        knobs.slide("metal", one.metal, 0, 1);
    }
    std::uint64_t state() const override { return mix(kNothingYet, where_.size()); }

private:
    static constexpr int kAcross = 7;
    void put(Place at, const Surface& surface) {
        where_.push_back(at);
        things_.push_back({.at = {}, .surface = surface});
    }
    Painter& painter_;
    Yard yard_;
    ShapeHandle ball_;
    std::vector<Place> where_;
    std::vector<ShapeThing> things_;
    std::array<ShapeGroup, 1> groups_;
};

const SceneEntry kEntry{"Material balls", "Rough on the left, smooth on the right: red plastic in front, gold in the middle. In the last row plastic turns into steel. The smooth ones mirror the sky and the sun.",
                        [](Host& host) { return std::make_unique<MaterialBalls>(host); }};

}  // namespace

}  // namespace lab
