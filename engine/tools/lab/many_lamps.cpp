// Lamps that light what is round them: a thousand small ones over a floor with pillars, wandering slowly, and a large one on a post.
#include <array>
#include <cmath>
#include <optional>
#include <vector>

#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"
#include "engine/view/daylight.hpp"

namespace lab {

using namespace engine;

namespace {

class ManyLamps final : public Scene {
public:
    explicit ManyLamps(Host& host) : painter_(host.painter()), yard_(host), ball_(painter_.keep_shape(ball(12))), large_(painter_.keep_shape(ball(64))) {
        yard_.fill({-30, -1, -30}, {29, -1, 29}, Yard::stone);
        for (int x = -24; x <= 24; x += 8) {
            for (int z = -24; z <= 24; z += 8) {
                yard_.fill({x, 0, z}, {x + 1, 3 + (x * x + z * z) / 8 % 3, z + 1}, Yard::stone);
            }
        }
        yard_.finish();
        for (int i = 0; i < kMany; ++i) {
            const float round = 2.399963F * static_cast<float>(i), far = 29 * std::sqrt((static_cast<float>(i) + 0.5F) / kMany);  // evenly over a disc, as in a sunflower
            const float hue = static_cast<float>(i % 7) / 7 * 6.2831853F;
            const auto part = [&](float turn) { return 0.5F + 0.5F * std::cos(hue + turn); };
            starts_.push_back({far * std::cos(round), 0.35F + 0.25F * static_cast<float>(i % 5), far * std::sin(round)});
            colours_.push_back({part(0), part(2.0943951F), part(4.1887902F)});
        }
        things_.resize(static_cast<std::size_t>(kMany));
        for (int i = 0; i < 3; ++i) {
            shown_.push_back({.at = {}, .surface = {.red = 0.8F, .green = 0.8F, .blue = 0.8F, .rough = 0.15F + 0.35F * static_cast<float>(i), .metal = i == 1 ? 1.0F : 0.0F}});
        }
    }
    ~ManyLamps() override {
        painter_.place_shapes({});
        painter_.forget_shape(ball_);
        painter_.forget_shape(large_);
    }

    std::optional<Daylight> daylight() const override {
        // Dusk: else the sun would drown them.
        Daylight dusk = daylight_at(unit({-0.8F, 0.06F, 0.5F}));
        dusk.sun_light = dusk.sun_light * 0.05F;
        for (Vec3& sky : dusk.sky_light) {
            sky = sky * 0.12F;
        }
        for (std::array<float, 4>& sky : dusk.sky) {
            for (float& part : sky) {
                part *= 0.12F;
            }
        }
        dusk.glowing = 3;
        return dusk;
    }
    View view() const override { return {{5, 9, 25}, {4, 0, 4}}; }
    void step() override { ++steps_; }
    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        const float now = static_cast<float>(static_cast<double>(steps_) + share) / 60;
        for (std::size_t i = 0; i < starts_.size(); ++i) {
            const float own = now * (0.4F + 0.1F * static_cast<float>(i % 4)) + static_cast<float>(i);
            const Place at{static_cast<double>(starts_[i].x + 0.8F * std::cos(own)), static_cast<double>(starts_[i].y), static_cast<double>(starts_[i].z + 0.8F * std::sin(own))};
            picture.lamps.push_back({at, colours_[i] * bright_, reach_});
            things_[i] = {.at = sized(placement(Transform{at, {}}, picture.camera.eye), {0.06F, 0.06F, 0.06F}), .surface = {.red = 0, .green = 0, .blue = 0, .shines = {colours_[i].x, colours_[i].y, colours_[i].z}}};
        }
        for (std::size_t i = 0; i < shown_.size(); ++i) {
            shown_[i].at = sized(placement(Transform{{2.6 + 2.2 * static_cast<double>(i), 0.9, 13}, {}}, picture.camera.eye), {0.9F, 0.9F, 0.9F});
        }
        groups_ = {{{.shape = ball_, .things = things_}, {.shape = large_, .things = shown_}}};
        painter_.place_shapes(groups_);
    }
    void knobs(Knobs& knobs) override {
        knobs.heading("The lamps");
        knobs.slide("bright", bright_, 0, 5);
        knobs.slide("reach", reach_, 0.5F, 8);
    }
    std::uint64_t state() const override { return mix(kNothingYet, steps_); }

private:
    static constexpr int kMany = 1000;
    Painter& painter_;
    Yard yard_;
    ShapeHandle ball_, large_;
    std::vector<Vec3> starts_, colours_;
    std::vector<ShapeThing> things_, shown_;
    std::array<ShapeGroup, 2> groups_;
    float bright_ = 0.6F, reach_ = 3;
    int steps_ = 0;
};

const SceneEntry kEntry{"Many lamps", "A thousand small lamps at dusk, each of which lights the floor, the pillars and the three balls near it. Tab: how bright they are and how far they reach.",
                        [](Host& host) { return std::make_unique<ManyLamps>(host); }};

}  // namespace

}  // namespace lab
