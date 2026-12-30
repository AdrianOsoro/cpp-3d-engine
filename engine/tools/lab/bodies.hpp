// Rigid bodies as a scene shows them: boxes as solid models, and balls as outlines until there are models of triangles. What sleeps is
// darker.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/base/rotation.hpp"
#include "engine/rigid/world.hpp"
#include "engine/view/model.hpp"

namespace lab {

inline void draw_ball(engine::Picture& picture, const engine::Transform& at, float radius, engine::Colour colour) {
    constexpr int kParts = 32;
    for (int circle = 0; circle < 6; ++circle) {  // six circles through its poles, so that one sees it roll
        const engine::Quat turn = engine::turn_about({0, 1, 0}, static_cast<float>(circle) * std::numbers::pi_v<float> / 6);
        engine::Place last;
        for (int i = 0; i <= kParts; ++i) {
            const float angle = 2 * std::numbers::pi_v<float> * static_cast<float>(i) / kParts;
            const engine::Place next = at.put(turned(turn, {radius * std::cos(angle), radius * std::sin(angle), 0}));
            if (i > 0) {
                picture.lines.line(last, next, colour);
            }
            last = next;
        }
    }
}

// Collects the bodies of one picture. All boxes of one size and colour are one model, made when the first of them is seen.
class Bodies {
public:
    explicit Bodies(engine::Painter& painter) : painter_(painter) {}
    ~Bodies() {
        painter_.place_models({});
        for (const Kind& kind : kinds_) {
            painter_.forget_model(kind.model);
        }
    }
    Bodies(const Bodies&) = delete;
    Bodies& operator=(const Bodies&) = delete;

    void begin() {
        for (Kind& kind : kinds_) {
            kind.placements.clear();
            kind.variants.clear();
        }
    }
    void draw(engine::Picture& picture, const engine::rigid::Solid& solid, const engine::Transform& at, engine::Colour colour, bool asleep) {
        if (solid.shape == engine::rigid::Shape::ball) {
            const auto half = [](std::uint8_t c) { return static_cast<std::uint8_t>(c / 2); };
            draw_ball(picture, at, solid.half.x, asleep ? engine::Colour{half(colour.red), half(colour.green), half(colour.blue)} : colour);
            return;
        }
        Kind& kind = kind_of(solid.half, colour);
        kind.placements.push_back(placement(at, picture.camera.eye));
        const std::size_t shade = kind.variants.size() % kShades.size();  // neighbours in a stack can be told apart
        kind.variants.push_back(static_cast<std::uint16_t>(2 * shade + (asleep ? 1 : 0)));
    }
    void end() {  // the painter looks at the lists when it draws, so they stay until the next begin()
        groups_.clear();
        for (const Kind& kind : kinds_) {
            groups_.push_back({kind.model, kind.placements, kind.variants});
        }
        painter_.place_models(groups_);
    }

private:
    struct Kind {
        engine::Vec3 half;
        engine::Colour colour;
        engine::ModelHandle model{};
        std::vector<engine::Placement> placements;
        std::vector<std::uint16_t> variants;
    };

    Kind& kind_of(engine::Vec3 half, engine::Colour colour) {
        for (Kind& kind : kinds_) {
            if (kind.half == half && kind.colour == colour) {
                return kind;
            }
        }
        const auto linear = [](std::uint8_t c) { return std::pow(static_cast<float>(c) / 255, 2.2F); };
        engine::BoxModel box{.name = "body", .drives = {}, .parts = {{.name = "all", .on = -1, .pivot = {}, .motions = {}}}, .boxes = {{.low = half * -1, .high = half}}, .palette = {}, .colours = 1, .variants = 2 * kShades.size()};
        for (const float shade : kShades) {
            for (const float light : {shade, shade * kAsleep}) {
                box.palette.push_back({linear(colour.red) * light, linear(colour.green) * light, linear(colour.blue) * light});
            }
        }
        return kinds_.emplace_back(Kind{half, colour, painter_.keep_model(box), {}, {}});
    }

    static constexpr std::array<float, 3> kShades{1, 0.72F, 0.86F};
    static constexpr float kAsleep = 0.35F;  // of the light that it throws back awake
    engine::Painter& painter_;
    std::vector<Kind> kinds_;
    std::vector<engine::ModelGroup> groups_;
};

}  // namespace lab
