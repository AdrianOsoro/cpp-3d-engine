// Hulls: sixty stones, no two alike, come down on each other between a few slabs, a wedge and a prism, and lie still.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <vector>

#include "engine/rigid/shapes/hull.hpp"
#include "engine/rigid/shapes/touch.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/noises.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"

namespace lab {

using namespace engine;

namespace {

// Numbers from 0 to 1 that are the same everywhere.
struct Chance {
    std::uint32_t now = 20;
    float some(float low, float high) {
        now = now * 1664525U + 1013904223U;
        return low + (high - low) * static_cast<float>(now >> 8) / 16777216.0F;
    }
    Vec3 direction() {
        for (;;) {
            if (const Vec3 v{some(-1, 1), some(-1, 1), some(-1, 1)}; dot(v, v) < 1 && dot(v, v) > 0.01F) {
                return unit(v);
            }
        }
    }
};

class Stones final : public Scene {
public:
    explicit Stones(Host& host) : jobs_(host.jobs()), yard_(host), bodies_(host.painter()), noises_(host) {
        yard_.fill({-20, -1, -20}, {19, -1, 19}, Yard::stone);
        yard_.finish();
        rigid::Setup ground{.solid = {.half = {20, 0.5F, 20}}, .where = {{0, -0.5, 0}, {}}, .density = 0};
        world_.add(ground);

        Chance chance;
        for (int i = 0; i < 3; ++i) {  // three slabs on each other, each a quarter turned
            const double up = 0.15 + 0.3 * i;
            add(slab(chance), {{-5.2, up, 0.6}, turn_about({0, 1, 0}, 1.7F * static_cast<float>(i))}, {176, 170, 158});
        }
        add(slab(chance), {{4.2, 1.0, 1.5}, turn_about({0, 0, 1}, 0.8F)}, {176, 170, 158});  // falls over
        const std::vector<Vec3> wedge{{-1.1F, 0, -0.7F}, {-1.1F, 0, 0.7F}, {1.1F, 0, -0.7F}, {1.1F, 0, 0.7F}, {-1.1F, 1.1F, -0.7F}, {-1.1F, 1.1F, 0.7F}};
        add(wedge, {{2.6, 0, -1.6}, turn_about({0, 1, 0}, -0.5F)}, {196, 120, 84});
        std::vector<Vec3> prism;  // six-sided
        for (int i = 0; i < 6; ++i) {
            const Vec3 side = turned(turn_about({0, 1, 0}, std::numbers::pi_v<float> / 3 * static_cast<float>(i)), {0.55F, 0, 0});
            prism.push_back(side), prism.push_back(side + Vec3{0, 1.7F, 0});
        }
        add(prism, {{-2.7, 0, -1.9}, turn_about({0, 1, 0}, 0.3F)}, {112, 128, 140});
        for (int i = 0; i < 60; ++i) {
            constexpr std::array<Colour, 4> kGreys{Colour{150, 146, 138}, {128, 126, 124}, {170, 158, 140}, {140, 132, 118}};
            const float size = chance.some(0.35F, 0.7F);
            const int place = i % 6, layer = i / 6;  // six in each layer: one in the middle and five round it
            const double far = place == 0 ? 0 : 1.45, round = 1.2566 * place + 0.5 * layer;
            const Vec3 axis = chance.direction();
            add(stone(chance, size), {{far * std::cos(round), 1.3 + 1.25 * layer, far * std::sin(round)}, turn_about(axis, chance.some(0, 3))}, kGreys[static_cast<std::size_t>(i) % kGreys.size()]);
        }
    }

    View view() const override { return {{-3.6, 3.0, 8.2}, {-0.7, 0.7, 0}}; }

    void step() override {
        for (Shown& s : shown_) {
            s.before = world_.where(s.id);
        }
        ++steps_;
        world_.step(1.0F / 60, &jobs_);
        noises_.knocks(world_, [](rigid::BodyId) { return Matter::stone; });
    }

    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        bodies_.begin();
        std::uint64_t who = 0;
        for (const Shown& s : shown_) {
            // What sleeps is not darker here: one looks at the stones, and they all end asleep.
            bodies_.draw(picture, s.solid, between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, false, ++who);
        }
        bodies_.end();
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
            const Transform& t = world_.where(shown_[i].id);
            float lowest = 0;
            for (int c = 0; c < shown_[i].hull->corners(); ++c) {
                lowest = std::min(lowest, static_cast<float>(t.at.y) + turned(t.turn, shown_[i].hull->corner(c)).y);
            }
            if (lowest < (steps_ < kStill ? -0.15F : -0.03F)) {  // a heavy one that falls on another drives it in for a moment
                return std::format("stone {} is {:.0f} cm in the ground", i, -100 * lowest);
            }
            if (i < 3 && length(t.at - shown_[i].starts) > 0.02F) {
                return std::format("slab {} of the three on each other does not lie still", i);
            }
        }
        if (steps_ == kStill && world_.awake() > 0) {
            return std::format("after {} s {} of them still move", kStill / 60, world_.awake());
        }
        return {};
    }

private:
    static constexpr int kStill = 1200;
    struct Shown {
        rigid::BodyId id;
        std::shared_ptr<const rigid::Hull> hull;
        rigid::Solid solid;
        Colour colour;
        Transform before;
        Place starts = before.at;
    };

    static std::vector<Vec3> slab(Chance& chance) {  // broken out of a flat layer: a rough outline, the same above and below
        std::vector<Vec3> out;
        for (int i = 0; i < 9; ++i) {
            const float far = chance.some(0.75F, 1);
            const Vec3 side = turned(turn_about({0, 1, 0}, 2 * std::numbers::pi_v<float> / 9 * static_cast<float>(i)), {far, 0, 0});
            out.push_back(Vec3{side.x, -0.15F, side.z * 0.7F}), out.push_back(Vec3{side.x * 0.96F, 0.15F, side.z * 0.67F});
        }
        return out;
    }
    static std::vector<Vec3> stone(Chance& chance, float size) {
        const Vec3 wide{chance.some(0.7F, 1) * size, chance.some(0.5F, 0.8F) * size, chance.some(0.6F, 1) * size};
        std::vector<Vec3> out;
        for (int i = 0; i < 22; ++i) {
            const Vec3 v = chance.direction() * chance.some(0.85F, 1);
            out.push_back({v.x * wide.x, v.y * wide.y, v.z * wide.z});
        }
        return out;
    }

    // `where`: of the points as they are given. The body's own middle and axes are those of the hull.
    void add(std::span<const Vec3> points, const Transform& where, Colour colour) {
        const auto hull = std::make_shared<const rigid::Hull>(points);
        const Local lies = hull->lies();
        const Quat turn = where.turn * back(lies.turn);
        const rigid::Setup s{.where = {where.at + turned(turn, lies.at) * -1, turn}, .density = 2600, .friction = 0.7F, .hull = hull};
        shown_.push_back({world_.add(s), hull, rigid::solid_of(*hull), colour, s.where});
    }

    Jobs& jobs_;
    Yard yard_;
    Bodies bodies_;
    Noises noises_;
    rigid::World world_;
    std::vector<Shown> shown_;
    int steps_ = 0;
};

const SceneEntry kEntry{"Stones", "Sixty stones, each of another shape, come down between slabs, a wedge and a six-sided block. They tumble over their edges and come to rest on their faces; the three slabs on the left stay on each other. None may sink into the ground, and after twenty seconds nothing may move.",
                        [](Host& host) { return std::make_unique<Stones>(host); }};

}  // namespace

}  // namespace lab
