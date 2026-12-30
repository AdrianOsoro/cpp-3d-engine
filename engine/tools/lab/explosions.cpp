// An explosion between a wall of bricks, a row of pins, and a strong wall that shelters the crates behind it. There are no cells.
#include "engine/rigid/explosion.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;

namespace {

constexpr float kStep = 1.0F / 60;
constexpr Colour kGrass{105, 112, 104}, kStone{150, 150, 158}, kBrick{176, 92, 70}, kWood{200, 140, 80}, kRed{235, 90, 75}, kYellow{250, 205, 80}, kBlue{90, 150, 240};

class Explosions final : public Scene {
public:
    explicit Explosions(Host& host) : jobs_(host.jobs()), painter_(host.painter()), bodies_(painter_), glow_(painter_.keep_shape(ball(48))) { build(); }
    ~Explosions() override {
        painter_.place_shapes({});
        painter_.forget_shape(glow_);
    }
    View view() const override { return {{1.2, 5.2, 9.5}, {0.2, 0, -0.6}}; }

    void step() override {
        if (steps_ > 0 && steps_ % kRound == 0) {
            build();
        }
        for (Shown& s : shown_) {
            s.before = world_.where(s.id);
        }
        if (steps_ % kRound == kBang) {
            pushed_ = rigid::explode(world_, {.at = kAt, .strength = strength_, .reach = 12}, &jobs_).size();
        }
        ++steps_;
        world_.step(kStep, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        bodies_.begin();
        std::uint64_t who = 0;
        for (const Shown& s : shown_) {
            bodies_.draw(picture, s.solid, between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, false, ++who);
        }
        fire_.clear();
        const float since = static_cast<float>(static_cast<double>(steps_ % kRound - kBang - 1) + share) * kStep;
        if (const float part = since / kFlash; part >= 0 && part < 1) {  // it swells fast, then goes out
            const float left = (1 - part) * (1 - part), wide = 0.3F + 0.9F * std::sqrt(part);
            picture.lamps.push_back({.at = kAt + Vec3{0, 0.3F, 0}, .light = Vec3{1, 0.55F, 0.2F} * (30 * left), .reach = 14, .shadows = true, .body = 1.8F});  // the fire throws no shadow of its own
            for (int i = 0; i < kPuffs; ++i) {  // evenly over half a ball, each in its own shade: bright yellow to dark red
                const float up = (static_cast<float>(i) + 0.5F) / kPuffs, round = 2.399963F * static_cast<float>(i), out = std::sqrt(1 - up * up), own = static_cast<float>(i * 7 % kPuffs) / kPuffs;
                const Vec3 at = Vec3{out * std::cos(round), up * 0.9F, out * std::sin(round)} * (wide * (0.7F + 0.3F * own));
                const float size = wide * (0.3F + 0.2F * own) * (1 - 0.6F * part), hot = left * (0.35F + own);
                fire_.push_back({.at = sized(placement(Transform{kAt + at, {}}, picture.camera.eye), {size, size, size}), .surface = {.red = 0, .green = 0, .blue = 0, .shines = {2.6F * hot, 0.9F * hot * (0.4F + own), 0.06F * hot}}});
            }
        } else if (steps_ % kRound <= kBang) {
            fire_.push_back({.at = sized(placement(Transform{kAt, {}}, picture.camera.eye), {0.2F, 0.2F, 0.2F}), .surface = {.red = 0.5F, .green = 0.02F, .blue = 0.02F}});  // what will go off
        }
        group_ = {{{.shape = glow_, .things = fire_}}};
        bodies_.end(group_);
    }
    void knobs(Knobs& knobs) override {
        knobs.heading("The next explosion");
        knobs.slide("strength", strength_, 0, 10'000);
    }

    std::uint64_t state() const override {
        std::uint64_t all = mix(kNothingYet, static_cast<std::uint64_t>(pushed_));
        for (const Shown& s : shown_) {
            const Place at = world_.where(s.id).at;
            all = mix(mix(mix(all, at.x), at.y), at.z);
        }
        return all;
    }
    std::string wrong() const override {
        const int now = steps_ % kRound;
        for (const Shown& s : shown_) {
            const Vec3 moved = world_.where(s.id).at - s.start;
            const float far = std::sqrt(dot(moved, moved));
            if (s.sheltered && far > 0.05F) {
                return std::format("a crate behind the strong wall was moved by {:.2f} m", static_cast<double>(far));
            }
            if (s.near && strength_ >= kUsual && now == kBang + 60 && far < 0.5F) {
                return std::format("something close to the explosion only moved by {:.2f} m", static_cast<double>(far));
            }
        }
        return {};
    }

private:
    static constexpr int kBang = 60, kRound = 480;
    static constexpr int kPuffs = 40;
    static constexpr float kFlash = 0.35F, kUsual = 3500;  // seconds; and newton seconds on a square metre
    static constexpr Place kAt{0, 0.35, 0};
    struct Shown {
        BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
        Place start;
        bool sheltered = false, near = false;
    };

    Shown& put(const rigid::Solid& solid, Place at, Colour colour, float density) {
        rigid::Setup s{.solid = solid, .where = {at, {}}};
        s.density = density;
        return shown_.emplace_back(Shown{world_.add(s), solid, colour, s.where, at});
    }
    void build() {
        for (const Shown& s : shown_) {
            world_.remove(s.id);
        }
        shown_.clear();
        put({.half = {14, 0.5F, 9}}, {0, -0.5, 0}, kGrass, 0);
        for (int row = 0; row < 8; ++row) {  // each row half a brick on from the one below
            for (int i = 0; i < 7; ++i) {
                put({.half = {0.15F, 0.125F, 0.248F}}, {-2.6, 0.125 + 0.25 * row, (i - 3) * 0.5 + (row % 2 == 0 ? 0.0 : 0.25)}, kBrick, 900);
            }
        }
        put({.half = {0.2F, 1, 1.7F}}, {2.6, 1, 0}, kStone, 0);
        for (int row = 0; row < 3; ++row) {
            for (int i = 0; i < 3 - row; ++i) {
                put({.half = {0.35F, 0.35F, 0.35F}}, {3.6, 0.35 + 0.7 * row, (i - (2 - row) * 0.5) * 0.75}, kWood, 400).sheltered = true;
            }
        }
        for (int i = 0; i < 5; ++i) {
            const double x = (i - 2) * 0.8;
            put({.shape = rigid::Shape::capsule, .half = {0.16F, 0.34F, 0}}, {x, 0.5, -2.4}, kYellow, 500).near = true;
            put({.shape = rigid::Shape::ball, .half = {0.25F, 0, 0}}, {x, 0.25, 2.2}, i % 2 == 0 ? kRed : kBlue, 300).near = true;
        }
    }

    Jobs& jobs_;
    Painter& painter_;
    Bodies bodies_;
    ShapeHandle glow_;
    rigid::World world_;
    std::vector<Shown> shown_;
    std::vector<ShapeThing> fire_;
    std::array<ShapeGroup, 1> group_;
    float strength_ = kUsual;
    std::size_t pushed_ = 0;
    int steps_ = 0;
};

const SceneEntry kEntry{"Explosions", "The small red charge goes off after a second. The bricks, pins and balls fly, each as its weight and its side to the blast say. The crates behind the strong wall do not move, for the blast does not go through walls. Tab: how strong the next one is.",
                        [](Host& host) { return std::make_unique<Explosions>(host); }};

}  // namespace

}  // namespace lab
