// A world without a single block: hills, a road that is cut into them, and a bridge over a gully, all of triangles. What is drawn is what the
// bodies touch. One ball rolls over the bridge, one under it, and crates and balls tumble down a hill.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <string>
#include <vector>

#include "engine/rigid/world.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kCell = 0.25F;            // metres
constexpr int kLong = 80, kWide = 64;     // metres, along the road (x) and across it (z)
constexpr float kRoad = 2.5F;             // half its width
constexpr float kGully = 7;               // half its width at the top, where the bridge begins
constexpr float kDeck = 0.4F, kKerb = 0.3F;  // how thick the bridge is, and how high and wide its kerbs

float smooth(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0F, 1.0F);
    return t * t * (3 - 2 * t);
}
float road(float x) { return 5 * smooth(-6, -34, x) + 3.4F * smooth(6, 34, x); }
float land(float x, float z) {
    const float hill = 3.4F + 2.2F * std::sin(x * 0.13F + 1) * std::cos(z * 0.17F) + 0.5F * std::sin(x * 0.4F + z * 0.31F) + 5 * smooth(8, 26, -z) * smooth(8, 22, x);
    const float over = road(x) + (hill - road(x)) * smooth(kRoad + 0.5F, 11, std::abs(z));
    const float floor = -3.6F - 0.11F * z + 0.06F * x * x;  // it falls towards the south, and what rolls in it stays in its middle
    return over + (floor - over) * (1 - smooth(2.5F, kGully, std::abs(x)));
}
Vec3 at_land(float x, float z) { return {x, land(x, z), z}; }

class Land {  // what is drawn, by colour, and all of it once more for the bodies
public:
    enum Kind { grass, rock, asphalt, concrete, kinds };

    Land() {
        for (int cell_x = 0; cell_x < static_cast<int>(kLong / kCell); ++cell_x) {
            for (int cell_z = 0; cell_z < static_cast<int>(kWide / kCell); ++cell_z) {
                const float x = static_cast<float>(cell_x) * kCell - kLong / 2.0F, z = static_cast<float>(cell_z) * kCell - kWide / 2.0F;
                const Vec3 a = at_land(x, z), b = at_land(x, z + kCell), c = at_land(x + kCell, z + kCell), d = at_land(x + kCell, z);
                const float middle_x = x + kCell / 2, middle_z = z + kCell / 2;
                const bool paved = std::abs(middle_z) < kRoad && std::abs(middle_x) > kGully;
                const Kind kind = paved ? asphalt : up(middle_x, middle_z).y < 0.8F ? rock : grass;
                triangle(kind, {a, b, c}, true);
                triangle(kind, {a, c, d}, true);
            }
        }
        // The bridge begins with the same corners as the road ends, so there is no gap and no step.
        for (float x = -kGully; x < kGully; x += kCell) {
            for (float z = -kRoad; z < kRoad; z += kCell) {
                quad({x, road(x), z}, {x, road(x), z + kCell}, {x + kCell, road(x + kCell), z + kCell}, {x + kCell, road(x + kCell), z});
            }
        }
        const float top = road(0), under = top - kDeck, high = top + kKerb;
        box({-kGully, under - 0.01F, -kRoad - kKerb}, {kGully, under, kRoad + kKerb});
        for (const float side : {-1.0F, 1.0F}) {
            const float in = side * kRoad, out = side * (kRoad + kKerb);
            box({-kGully, under, std::min(in, out)}, {kGully, high, std::max(in, out)});
        }
        for (const float x : {-3.5F, 3.5F}) {
            box({x - 0.3F, land(x, 0) - 1, -1.8F}, {x + 0.3F, under, 1.8F});
        }
    }

    const Shape& shape(Kind kind) const { return shapes_[kind]; }
    std::shared_ptr<const rigid::Ground> ground() const { return std::make_shared<const rigid::Ground>(corners_, triangles_); }

private:
    static Vec3 up(float x, float z) {
        constexpr float kStep = 0.05F;
        return unit({land(x - kStep, z) - land(x + kStep, z), 2 * kStep, land(x, z - kStep) - land(x, z + kStep)});
    }
    void triangle(Kind kind, std::array<Vec3, 3> corner, bool round) {
        const Vec3 flat = unit(cross(corner[1] - corner[0], corner[2] - corner[0]));
        for (const Vec3 at : corner) {
            shapes_[kind].triangles.push_back(static_cast<std::uint32_t>(shapes_[kind].corners.size()));
            shapes_[kind].corners.push_back({.at = at, .normal = round ? up(at.x, at.z) : flat});
            triangles_.push_back(static_cast<std::uint32_t>(corners_.size()));
            corners_.push_back(at);
        }
    }
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
        triangle(concrete, {a, b, c}, false);
        triangle(concrete, {a, c, d}, false);
    }
    void box(Vec3 low, Vec3 high) {
        const auto at = [&](int x, int y, int z) { return Vec3{x != 0 ? high.x : low.x, y != 0 ? high.y : low.y, z != 0 ? high.z : low.z}; };
        quad(at(0, 1, 0), at(0, 1, 1), at(1, 1, 1), at(1, 1, 0));
        quad(at(0, 0, 0), at(1, 0, 0), at(1, 0, 1), at(0, 0, 1));
        quad(at(0, 0, 0), at(0, 0, 1), at(0, 1, 1), at(0, 1, 0));
        quad(at(1, 0, 0), at(1, 1, 0), at(1, 1, 1), at(1, 0, 1));
        quad(at(0, 0, 1), at(1, 0, 1), at(1, 1, 1), at(0, 1, 1));
        quad(at(0, 0, 0), at(0, 1, 0), at(1, 1, 0), at(1, 0, 0));
    }

    std::array<Shape, kinds> shapes_;
    std::vector<Vec3> corners_;
    std::vector<std::uint32_t> triangles_;
};

class HillsAndABridge final : public Scene {
public:
    explicit HillsAndABridge(Host& host) : jobs_(host.jobs()), painter_(host.painter()), bodies_(host.painter()) {
        const Land land;
        for (std::size_t kind = 0; kind < Land::kinds; ++kind) {
            shapes_[kind] = painter_.keep_shape(land.shape(static_cast<Land::Kind>(kind)));
        }
        rigid::Setup ground;
        ground.ground = land.ground();
        world_.add(ground);
        over_ = ball({-31, road(-31) + 0.8, 0.3}, 0.8F, {255, 110, 90});
        under_ = ball({0.4, lab::land(0.4F, -13) + 0.6, -13}, 0.6F, {255, 220, 90});
        for (int i = 0; i < 60; ++i) {  // over the slope of the high hill
            const float x = 17 + static_cast<float>(i % 4) * 1.5F, z = -21 + static_cast<float>(i / 4 % 5) * 1.5F;
            const Place at{x, lab::land(x, z) + 1.5 + (i / 20) * 1.4, z};
            if (i % 3 == 0) {
                ball(at, 0.45F, {130, 200, 255});
            } else {
                rigid::Setup crate{.solid = {.half = {0.45F, 0.35F, 0.55F}}, .where = {at, looking(static_cast<float>(i), 0.3F)}};
                show(crate, i % 3 == 1 ? Colour{230, 170, 90} : Colour{140, 220, 140});
            }
        }
    }
    ~HillsAndABridge() override {
        painter_.place_shapes({});
        for (const ShapeHandle shape : shapes_) {
            painter_.forget_shape(shape);
        }
    }
    HillsAndABridge(const HillsAndABridge&) = delete;
    HillsAndABridge& operator=(const HillsAndABridge&) = delete;

    View view() const override { return {{-3.5, 7.5, 25}, {2.5, 0.2, -3}}; }

    void step() override {
        for (Shown& s : shown_) {
            s.before = world_.where(s.id);
        }
        world_.step(1.0F / 60, &jobs_);
        ++steps_;
        const Place red = world_.where(over_).at, yellow = world_.where(under_).at;
        crossed_ = crossed_ || red.x > kGully;
        passed_under_ = passed_under_ || (std::abs(yellow.x) < 3 && yellow.z > kRoad + 1 && yellow.y < -1);
    }

    void draw(Picture& picture, double share) override {
        const std::array<Surface, Land::kinds> looks{{
            {.red = 0.13F, .green = 0.24F, .blue = 0.06F}, {.red = 0.24F, .green = 0.21F, .blue = 0.18F}, {.red = 0.05F, .green = 0.05F, .blue = 0.055F, .rough = 0.8F}, {.red = 0.42F, .green = 0.4F, .blue = 0.37F}}};
        for (std::size_t kind = 0; kind < Land::kinds; ++kind) {
            land_[kind] = {placement(Transform{}, picture.camera.eye), looks[kind]};
            land_groups_[kind] = {.shape = shapes_[kind], .things = {&land_[kind], 1}, .who = {}};
        }
        bodies_.begin();
        for (std::size_t i = 0; i < shown_.size(); ++i) {
            const Shown& s = shown_[i];
            bodies_.draw(picture, s.solid, between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, world_.asleep(s.id), i + 1);
        }
        bodies_.end(land_groups_);
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const Shown& s : shown_) {
            const Transform& t = world_.where(s.id);
            all = mix(mix(mix(all, t.at.x), t.at.y), t.at.z);
            all = mix(mix(mix(mix(all, t.turn.x), t.turn.y), t.turn.z), t.turn.w);
        }
        return all;
    }

    std::string wrong() const override {
        for (std::size_t i = 0; i < shown_.size(); ++i) {
            const Place at = world_.where(shown_[i].id).at;
            const bool over_land = std::abs(at.x) < kLong / 2.0 - 1 && std::abs(at.z) < kWide / 2.0 - 1;
            if (over_land && at.y < land(static_cast<float>(at.x), static_cast<float>(at.z)) + 0.1) {
                return std::format("body {} is in the ground", i);
            }
        }
        if (steps_ == kEnd && !crossed_) {
            return "the red ball did not get over the bridge";
        }
        if (steps_ == kEnd && !passed_under_) {
            return "the yellow ball did not get through under the bridge";
        }
        return {};
    }

private:
    static constexpr int kEnd = 900;
    struct Shown {
        rigid::BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
    };

    rigid::BodyId show(const rigid::Setup& setup, Colour colour) {
        const rigid::BodyId id = world_.add(setup);
        shown_.push_back({id, setup.solid, colour, setup.where});
        return id;
    }
    rigid::BodyId ball(Place at, float radius, Colour colour) { return show({.solid = {.shape = rigid::Shape::ball, .half = {radius, 0, 0}}, .where = {at, {}}}, colour); }

    Jobs& jobs_;
    Painter& painter_;
    Bodies bodies_;
    rigid::World world_;
    std::array<ShapeHandle, Land::kinds> shapes_{};
    std::array<ShapeThing, Land::kinds> land_;
    std::array<ShapeGroup, Land::kinds> land_groups_;
    std::vector<Shown> shown_;
    rigid::BodyId over_, under_;
    int steps_ = 0;
    bool crossed_ = false, passed_under_ = false;
};

const SceneEntry kEntry{"Hills and a bridge", "No block anywhere: the land, the road and the bridge are triangles. The red ball rolls down the road and over the bridge, the yellow one through under it. Crates and balls tumble down the hill and come to rest. Nothing may sink in, and nothing may hop where two triangles meet.",
                        [](Host& host) { return std::make_unique<HillsAndABridge>(host); }};

}  // namespace

}  // namespace lab
