// Five who walk where there are no cells, each past something else: stairs, a round hill, a slope that is too steep, crates in the way, and a sledge.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <string>
#include <vector>

#include "engine/rigid/people/walker.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/checkered_land.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kHalf = 24;  // metres: half the land's size
constexpr float kPace = 2.2F, kGlide = 1;  // metres a second: of those who walk, and of the sledge
constexpr float kLanes[] = {-5, 1.5F, -11, 6, 12.5F};  // the z of each: what is high lies behind
constexpr float kPi = 3.14159265F;

// A round hill in the second lane and one with steep sides in the third.
float land(float x, float z) {
    const float far = std::hypot(x, z - kLanes[1]);
    const float round = far < 5 ? 1.1F * (1 + std::cos(far * kPi / 5)) : 0;
    const float steep = std::abs(z - kLanes[2]) < 2 ? std::clamp((3 - std::abs(x)) * 2, 0.0F, 3.0F) : 0;
    return std::max(round, steep);
}

class WalkersWithoutCells final : public Scene {
public:
    explicit WalkersWithoutCells(Host& host) : jobs_(host.jobs()), painter_(host.painter()), bodies_(host.painter()) {
        for (int i = 0; i < 7; ++i) {  // up seven steps, and down as many
            const float x = -4.2F + static_cast<float>(i) * 0.4F, high = static_cast<float>(i + 1) * 0.28F;
            block({x, 0, kLanes[0] - 1.5F}, {x + 0.4F, high, kLanes[0] + 1.5F});
            block({-x - 0.4F, 0, kLanes[0] - 1.5F}, {-x, high, kLanes[0] + 1.5F});
        }
        block({-1.4F, 0, kLanes[0] - 1.5F}, {1.4F, 7 * 0.28F, kLanes[0] + 1.5F});
        for (int i = 0; i < 9; ++i) {  // three high and three wide
            const float z = kLanes[3] + static_cast<float>(i % 3 - 1) * 0.62F;
            const int layer = i / 3;
            loose({.solid = {.half = {0.3F, 0.3F, 0.3F}}, .where = {{-2, 0.3 + layer * 0.6, z}, {}}, .density = 60}, {230, 170, 90});
        }
        rigid::Setup sledge{.solid = {.half = {1.5F, 0.15F, 1}}, .where = {{-8, 0.15, kLanes[4]}, {}}, .velocity = {kGlide, 0, 0}};
        sledge.friction = 0;
        loose(sledge, {140, 220, 140});
        constexpr Colour colours[] = {{255, 110, 90}, {255, 220, 90}, {190, 120, 230}, {110, 170, 255}, {250, 250, 250}};
        for (std::size_t i = 0; i < std::size(kLanes); ++i) {
            const bool rides = i == 4;
            const Place from{-8, rides ? 0.31 : 0.01, kLanes[i]};
            people_.push_back({rigid::Walker(from), colours[i], from});
        }
    }

    View view() const override { return {{9, 12.5, 24}, {0.2, 0, 0}}; }

    void step() override {
        for (Shown& s : shown_) {
            s.before = world_.where(s.id);
        }
        ++steps_;
        for (std::size_t i = 0; i < people_.size(); ++i) {
            Person& p = people_[i];
            p.before = p.walker.feet();
            p.top = std::max(p.top, p.before.y);
            const bool walks = steps_ > kWaits && i != 4 && p.before.x < 8;
            p.walker.step(world_, {.velocity = {walks ? kPace : 0, 0, 0}}, 1.0F / 60);
        }
        world_.step(1.0F / 60, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        bodies_.begin();
        std::uint64_t who = 0;
        for (const Shown& s : shown_) {
            bodies_.draw(picture, s.solid, between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, false, ++who);
        }
        for (const Person& p : people_) {
            const Transform feet = between({p.before, {}}, {p.walker.feet(), {}}, static_cast<float>(share));
            bodies_.draw(picture, kPerson, {feet.at + Vec3{0, 0.9F, 0}, {}}, p.colour, false, ++who);
            bodies_.draw(picture, kEyes, {feet.at + Vec3{0.24F, 1.55F, 0}, {}}, {50, 50, 60}, false, ++who);
        }
        bodies_.end(land_.seen_from(picture.camera.eye));
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        const auto add = [&](Place at) { all = mix(mix(mix(all, at.x), at.y), at.z); };
        for (const Shown& s : shown_) {
            add(world_.where(s.id).at);
        }
        for (const Person& p : people_) {
            add(p.walker.feet());
        }
        return all;
    }

    std::string wrong() const override {
        for (std::size_t i = 0; i < people_.size(); ++i) {
            const Person& p = people_[i];
            const Place at = p.walker.feet();
            if (at.y < static_cast<double>(land(static_cast<float>(at.x), static_cast<float>(at.z))) - 0.05) {
                return std::format("walker {} is in the ground", i);
            }
            if (steps_ > kWaits && !p.walker.on_ground()) {
                return std::format("walker {} is in the air", i);
            }
            if (steps_ == kEnd && (i == 2 ? at.x > -2.5 : at.x < (i == 4 ? 4.5 : 7))) {
                return std::format("walker {} is at x = {:.2f}", i, at.x);
            }
        }
        if (steps_ == kEnd && (people_[0].top < 1.9 || people_[1].top < 2.1)) {
            return "nobody was on top of the stairs and of the round hill";
        }
        return {};
    }

private:
    static constexpr int kWaits = 60, kEnd = 780;
    static constexpr rigid::Solid kPerson{.shape = rigid::Shape::capsule, .half = {0.3F, 0.6F, 0}}, kEyes{.half = {0.1F, 0.08F, 0.2F}};
    struct Shown {
        rigid::BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
    };
    struct Person {
        rigid::Walker walker;
        Colour colour;
        Place before;
        double top = 0;
    };

    void block(Vec3 low, Vec3 high) {
        rigid::Setup s{.solid = {.half = (high - low) * 0.5F}, .where = {Place{} + (low + high) * 0.5F, {}}};
        s.density = 0;
        loose(s, {170, 170, 175});
    }
    rigid::BodyId loose(const rigid::Setup& setup, Colour colour) {
        const rigid::BodyId id = world_.add(setup);
        shown_.push_back({id, setup.solid, colour, setup.where});
        return id;
    }

    Jobs& jobs_;
    Painter& painter_;
    Bodies bodies_;
    rigid::World world_;
    CheckeredLand land_{painter_, world_, kHalf, land};
    std::vector<Shown> shown_;
    std::vector<Person> people_;
    int steps_ = 0;
};

const SceneEntry kEntry{"Walkers without cells", "Land of triangles and loose boxes, no cells. Red goes over the stairs, yellow over the round hill, purple does not get up the steep one, blue pushes through the crates, and white rides on a sledge. Nobody hops, hangs in the air or trembles.",
                        [](Host& host) { return std::make_unique<WalkersWithoutCells>(host); }};

}  // namespace

}  // namespace lab
