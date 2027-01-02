// Rigid bodies as a scene shows them, all as shapes of triangles: boxes, capsules, and balls in two shades, so that one sees them roll. What sleeps is darker.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/base/must.hpp"
#include "engine/base/rotation.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/view/material.hpp"
#include "engine/view/shape.hpp"

namespace lab {

// Whether no number but 0, which is nobody, is there twice. Nearly always they come in rising order, and then one look is enough; `spare` is for when not.
inline bool all_differ(std::span<const std::uint64_t> who, std::vector<std::uint64_t>& spare) {
    if (std::ranges::adjacent_find(who, std::ranges::greater_equal{}) == who.end()) {
        return true;
    }
    spare.assign(who.begin(), who.end());
    std::ranges::sort(spare);
    return std::ranges::adjacent_find(spare, [](std::uint64_t a, std::uint64_t b) { return a == b && a != 0; }) == spare.end();
}

// Collects the bodies of one picture. All boxes are one cube, each with its own size and colour. The card gets them in one call for each run
// of them that is in view.
class Bodies {
public:
    explicit Bodies(engine::Painter& painter) : painter_(painter), cube_(painter.keep_shape(engine::sharp_box({1, 1, 1}))) {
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
        painter_.place_shapes({});
        for (const engine::ShapeHandle half : halves_) {
            painter_.forget_shape(half);
        }
        for (const Pill& pill : pills_) {
            painter_.forget_shape(pill.shape);
        }
        painter_.forget_shape(cube_);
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
        boxes_.clear();
        who_of_boxes_.clear();
        alike_.clear();
    }
    // `who`: see DrawItem::thing. No two boxes may have the same, whatever their sizes, for all are one shape.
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
        Alike& alike = alike_to(solid.half, colour);
        const std::size_t shade = alike.many++ % kShades.size();  // neighbours in a stack can be told apart
        boxes_.push_back({sized(placement(at, picture.camera.eye), solid.half), tones_[alike.tone].surfaces[2 * shade + (asleep ? 1 : 0)]});
        who_of_boxes_.push_back(who);
    }
    // The painter looks at the lists when it draws, so they stay until the next begin(). `more`: what else of triangles is to be seen.
    void end(std::span<const engine::ShapeGroup> more = {}) {
        ENGINE_SHOULD(all_differ(who_of_boxes_, sorted_));
        shapes_.assign(more.begin(), more.end());
        shapes_.push_back({.shape = cube_, .things = boxes_, .who = who_of_boxes_});
        for (std::size_t half = 0; half < 2; ++half) {
            shapes_.push_back({.shape = halves_[half], .things = balls_[half], .who = who_of_balls_});
        }
        for (const Pill& pill : pills_) {
            shapes_.push_back({.shape = pill.shape, .things = pill.things, .who = pill.who});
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
    struct Alike {  // how many boxes of one size and colour there are in this picture so far
        engine::Vec3 half;
        engine::Colour colour;
        std::size_t tone = 0;  // in tones_
        std::size_t many = 0;
    };
    struct Tone {  // what boxes of one colour are made of: for each shade awake, then asleep. Kept, for it takes three powers to work out each
        engine::Colour colour;
        std::array<engine::Surface, 6> surfaces{};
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
    Alike& alike_to(engine::Vec3 half, engine::Colour colour) {
        for (Alike& alike : alike_) {
            if (alike.half == half && alike.colour == colour) {
                return alike;
            }
        }
        return alike_.emplace_back(Alike{.half = half, .colour = colour, .tone = tone_of(colour)});
    }
    std::size_t tone_of(engine::Colour colour) {
        const auto known = std::ranges::find(tones_, colour, &Tone::colour);
        if (known != tones_.end()) {
            return static_cast<std::size_t>(known - tones_.begin());
        }
        Tone& tone = tones_.emplace_back(Tone{.colour = colour});
        for (std::size_t i = 0; i < tone.surfaces.size(); ++i) {
            const engine::Material now = seen(colour, kShades[i / 2], i % 2 == 1);
            tone.surfaces[i] = {now.red, now.green, now.blue};
        }
        return tones_.size() - 1;
    }

    static constexpr std::array<float, 3> kShades{1, 0.72F, 0.86F};
    static constexpr float kAsleep = 0.35F;  // of the light that it throws back awake
    engine::Painter& painter_;
    engine::ShapeHandle cube_;
    std::vector<engine::ShapeThing> boxes_;
    std::vector<std::uint64_t> who_of_boxes_;
    std::vector<Alike> alike_;
    std::vector<Tone> tones_;
    std::vector<std::uint64_t> sorted_;  // of all_differ() alone, for its memory
    std::vector<Pill> pills_;
    std::array<engine::ShapeHandle, 2> halves_{};
    std::array<std::vector<engine::ShapeThing>, 2> balls_;
    std::vector<std::uint64_t> who_of_balls_;
    std::vector<engine::ShapeGroup> shapes_;
};

}  // namespace lab
