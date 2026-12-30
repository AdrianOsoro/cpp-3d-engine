// The eye gets used to the light: at dusk a strong lamp goes on and off again, and each time the picture is first too bright or too dark.
#include <array>
#include <cmath>
#include <optional>
#include <vector>

#include "engine/tools/lab/dusk.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"
#include "engine/view/eye.hpp"

namespace lab {

using namespace engine;

namespace {

class EyeAndLamp final : public Scene {
public:
    explicit EyeAndLamp(Host& host) : painter_(host.painter()), yard_(host), ball_(painter_.keep_shape(ball(48))) {
        yard_.fill({-20, -1, -20}, {19, -1, 19}, Yard::stone);
        for (int i = 0; i < 8; ++i) {  // pillars round the lamp
            const float turn = static_cast<float>(i) * 0.7853982F + 0.4F;
            const int x = static_cast<int>(std::round(7 * std::cos(turn))), z = static_cast<int>(std::round(7 * std::sin(turn)));
            yard_.fill({x, 0, z}, {x, 2 + i % 3, z}, i % 2 == 0 ? Yard::red : Yard::yellow);
        }
        yard_.fill({-1, 0, -1}, {0, 0, 0}, Yard::stone);
        yard_.finish();
        painter_.adapt_eye(eye_);
    }
    ~EyeAndLamp() override {
        painter_.adapt_eye({});
        painter_.place_shapes({});
        painter_.forget_shape(ball_);
    }

    View view() const override { return {{3, 6, 15}, {0, 1, 0}}; }
    std::optional<Daylight> daylight() const override { return dusk(0.05F); }
    void step() override { ++steps_; }
    void draw(Picture& picture, double) override {
        yard_.draw(picture);
        const Place at{0, 2.2, 0};
        const bool on = steps_ / kHalf % 2 == 1;
        if (on) {
            picture.lamps.push_back({at, Vec3{1, 0.8F, 0.55F} * bright_, 25, true, 0.55F});
        }
        const float shines = on ? 4.0F : 0.0F;
        things_ = {{{.at = sized(placement(Transform{at, {}}, picture.camera.eye), {0.5F, 0.5F, 0.5F}),
                     .surface = {.red = 0.05F, .green = 0.05F, .blue = 0.05F, .shines = {shines, shines * 0.8F, shines * 0.55F}}}}};
        groups_ = {{{.shape = ball_, .things = things_}}};
        painter_.place_shapes(groups_);
    }
    void knobs(Knobs& knobs) override {
        knobs.heading("The eye");
        bool changed = knobs.tick("gets used to the light", used_);
        changed |= knobs.slide("how far", eye_.follows, 0, 1);
        changed |= knobs.slide("opens in, seconds", eye_.opens_in, 0.1F, 5);
        changed |= knobs.slide("closes in, seconds", eye_.closes_in, 0.1F, 5);
        if (changed) {
            painter_.adapt_eye(used_ ? std::optional(eye_) : std::nullopt);
        }
        knobs.slide("the lamp", bright_, 0, 100);
    }
    std::uint64_t state() const override { return mix(kNothingYet, steps_); }

private:
    static constexpr int kHalf = 240;  // steps that the lamp is off, and then on
    Painter& painter_;
    Yard yard_;
    ShapeHandle ball_;
    std::array<ShapeThing, 1> things_;
    std::array<ShapeGroup, 1> groups_;
    EyeRules eye_;
    bool used_ = true;
    float bright_ = 25;
    int steps_ = 0;
};

const SceneEntry kEntry{"Eye and lamp", "At dusk a strong lamp goes on and off, four seconds each. It dazzles for a moment, then the eye has got used to it. Tab: how fast and how far.",
                        [](Host& host) { return std::make_unique<EyeAndLamp>(host); }};

}  // namespace

}  // namespace lab
