// Rigid bodies as a scene shows them: boxes as models, capsules and hulls as shapes of triangles, and balls too, in two shades so that one sees them
// roll. What sleeps is darker.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/base/rotation.hpp"
#include "engine/rigid/shapes/hull.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tools/lab/flat_faces.hpp"
#include "engine/view/model.hpp"

namespace lab {

// Collects the bodies of one picture. All boxes of one size and colour are one model, made when the first of them is seen.
class Bodies {
public:
    explicit Bodies(engine::Painter& painter) : painter_(painter) {
        constexpr int kParts = 48, kStripe = 6;  // so many of them round the ball have one shade
        const engine::Shape whole = engine::ball(kParts);
        for (std::size_t half = 0; half < 2; ++half) {
            engine::Shape part{.corners = whole.corners, .triangles = {}};
            for (std::size_t i = 0; i < whole.triangles.size(); i += 3) {
                const auto column = [&](std::size_t k) { return whole.triangles[i + k] % (kParts + 1); };
                if (std::min({column(0), column(1), column(2)}) / kStripe % 2 == half) {
                    part.triangles.insert(part.triangles.end(), whole.triangles.begin() + static_cast<std::ptrdiff_t>(i), whole.triangles.begin() + static_cast<std::ptrdiff_t>(i) + 3);
                }
            }
            halves_[half] = painter_.keep_shape(part);
        }
    }
    ~Bodies() {
        painter_.place_models({});
        painter_.place_shapes({});
        for (const engine::ShapeHandle half : halves_) {
            painter_.forget_shape(half);
        }
        for (const Pill& pill : pills_) {
            painter_.forget_shape(pill.shape);
        }
        for (const Stone& stone : stones_) {
            painter_.forget_shape(stone.shape);
        }
        for (const Kind& kind : kinds_) {
            painter_.forget_model(kind.model);
        }
    }
    Bodies(const Bodies&) = delete;
    Bodies& operator=(const Bodies&) = delete;

    void begin() {
        balls_[0].clear();
        balls_[1].clear();
        who_of_balls_.clear();
        for (Pill& pill : pills_) {
            pill.things.clear();
            pill.who.clear();
        }
        for (Stone& stone : stones_) {
            stone.things.clear();
            stone.who.clear();
        }
        for (Kind& kind : kinds_) {
            kind.placements.clear();
            kind.variants.clear();
            kind.who.clear();
        }
    }
    // `who`: see DrawItem::thing. A hull has to stay for as long as this does: it is known again by where it lies in memory.
    void draw(engine::Picture& picture, const engine::rigid::Solid& solid, const engine::Transform& at, engine::Colour colour, bool asleep, std::uint64_t who) {
        if (solid.shape == engine::rigid::Shape::ball) {
            const float size = solid.half.x;
            for (std::size_t half = 0; half < 2; ++half) {
                const engine::Material now = seen(colour, half == 0 ? 1 : 0.45F, asleep);
                balls_[half].push_back({sized(placement(at, picture.camera.eye), {size, size, size}), {now.red, now.green, now.blue}});
            }
            who_of_balls_.push_back(who);
            return;
        }
        if (solid.shape == engine::rigid::Shape::capsule) {
            Pill& pill = pill_of(solid.half);
            const engine::Material now = seen(colour, 1, asleep);
            pill.things.push_back({placement(at, picture.camera.eye), {now.red, now.green, now.blue}});
            pill.who.push_back(who);
            return;
        }
        if (solid.shape == engine::rigid::Shape::hull) {
            Stone& stone = stone_of(*solid.hull);
            const engine::Material now = seen(colour, 1, asleep);
            stone.things.push_back({placement(at, picture.camera.eye), {now.red, now.green, now.blue}});
            stone.who.push_back(who);
            return;
        }
        Kind& kind = kind_of(solid.half, colour);
        kind.placements.push_back(placement(at, picture.camera.eye));
        const std::size_t shade = kind.variants.size() % kShades.size();  // neighbours in a stack can be told apart
        kind.variants.push_back(static_cast<std::uint16_t>(2 * shade + (asleep ? 1 : 0)));
        kind.who.push_back(who);
    }
    // The painter looks at the lists when it draws, so they stay until the next begin(). `more`: what else of triangles is to be seen.
    void end(std::span<const engine::ShapeGroup> more = {}) {
        groups_.clear();
        for (const Kind& kind : kinds_) {
            groups_.push_back({.model = kind.model, .placements = kind.placements, .variants = kind.variants, .who = kind.who});
        }
        painter_.place_models(groups_);
        shapes_.assign(more.begin(), more.end());
        for (std::size_t half = 0; half < 2; ++half) {
            shapes_.push_back({.shape = halves_[half], .things = balls_[half], .who = who_of_balls_});
        }
        for (const Pill& pill : pills_) {
            shapes_.push_back({.shape = pill.shape, .things = pill.things, .who = pill.who});
        }
        for (const Stone& stone : stones_) {
            shapes_.push_back({.shape = stone.shape, .things = stone.things, .who = stone.who});
        }
        painter_.place_shapes(shapes_);
    }

private:
    struct Pill {  // all capsules of one size
        engine::Vec3 half;
        engine::ShapeHandle shape{};
        std::vector<engine::ShapeThing> things;
        std::vector<std::uint64_t> who;
    };
    struct Stone {  // all bodies that share one hull
        const engine::rigid::Hull* hull;
        engine::ShapeHandle shape{};
        std::vector<engine::ShapeThing> things;
        std::vector<std::uint64_t> who;
    };
    struct Kind {
        engine::Vec3 half;
        engine::Colour colour;
        engine::ModelHandle model{};
        std::vector<engine::Placement> placements;
        std::vector<std::uint16_t> variants;
        std::vector<std::uint64_t> who;
    };

    static engine::Material seen(engine::Colour colour, float shade, bool asleep) {
        const float light = asleep ? shade * kAsleep : shade;
        const auto linear = [&](std::uint8_t c) { return std::pow(static_cast<float>(c) / 255, 2.2F) * light; };
        return {linear(colour.red), linear(colour.green), linear(colour.blue)};
    }
    Pill& pill_of(engine::Vec3 half) {
        for (Pill& pill : pills_) {
            if (pill.half == half) {
                return pill;
            }
        }
        return pills_.emplace_back(Pill{half, painter_.keep_shape(engine::capsule(half.x, half.y, 32)), {}, {}});
    }
    Stone& stone_of(const engine::rigid::Hull& hull) {
        for (Stone& stone : stones_) {
            if (stone.hull == &hull) {
                return stone;
            }
        }
        return stones_.emplace_back(Stone{&hull, painter_.keep_shape(flat_faces(hull)), {}, {}});
    }
    Kind& kind_of(engine::Vec3 half, engine::Colour colour) {
        for (Kind& kind : kinds_) {
            if (kind.half == half && kind.colour == colour) {
                return kind;
            }
        }
        engine::BoxModel box{.name = "body", .drives = {}, .parts = {{.name = "all", .on = -1, .pivot = {}, .motions = {}}}, .boxes = {{.low = half * -1, .high = half}}, .palette = {}, .colours = 1, .variants = 2 * kShades.size()};
        for (const float shade : kShades) {
            box.palette.push_back(seen(colour, shade, false));
            box.palette.push_back(seen(colour, shade, true));
        }
        return kinds_.emplace_back(Kind{half, colour, painter_.keep_model(box), {}, {}, {}});
    }

    static constexpr std::array<float, 3> kShades{1, 0.72F, 0.86F};
    static constexpr float kAsleep = 0.35F;  // of the light that it throws back awake
    engine::Painter& painter_;
    std::vector<Kind> kinds_;
    std::vector<Pill> pills_;
    std::vector<Stone> stones_;
    std::vector<engine::ModelGroup> groups_;
    std::array<engine::ShapeHandle, 2> halves_{};
    std::array<std::vector<engine::ShapeThing>, 2> balls_;
    std::vector<std::uint64_t> who_of_balls_;
    std::vector<engine::ShapeGroup> shapes_;
};

}  // namespace lab
