// A pole that is kept upright by the cart on which it stands: a slider, a hinge and a motor work together, sixty times a second. Two light balls strike it
// and it stays up, a heavy one throws it over, and it swings itself up again. There are no cells.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/base/rotation.hpp"
#include "engine/tools/lab/cart_and_pole.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/triangles.hpp"
#include "engine/view/coverings.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;
using Does = PoleKeeper::Does;

namespace {

constexpr float kStep = 1.0F / 60, kQuarter = 1.5707963F;
constexpr double kHigh = 1.5;            // of the rail
constexpr float kEnds = CartAndPole::kReach + 0.32F;  // where the stands are
constexpr std::size_t kTrail = 60;       // steps that the ball's way stays to be seen

struct Throw {
    float side, radius, density, wait;  // from the west: -1; metres; kg/m3; seconds of quiet before it
};
constexpr std::array<Throw, 3> kThrows{{{-1, 0.055F, 190, 2.5F}, {1, 0.055F, 190, 4}, {-1, 0.11F, 900, 4}}};

constexpr Surface kSteel{.red = 0.56F, .green = 0.57F, .blue = 0.58F, .rough = 0.24F, .metal = 1}, kDark{.red = 0.022F, .green = 0.025F, .blue = 0.03F, .rough = 0.38F, .metal = 0.4F},
    kBrass{.red = 0.8F, .green = 0.56F, .blue = 0.22F, .rough = 0.2F, .metal = 1}, kRed{.red = 0.62F, .green = 0.03F, .blue = 0.02F, .rough = 0.16F}, kRubber{.red = 0.03F, .green = 0.17F, .blue = 0.5F, .rough = 0.5F},
    kIron{.red = 0.2F, .green = 0.2F, .blue = 0.21F, .rough = 0.45F, .metal = 1};

class PendulumOnACart final : public Scene {
public:
    explicit PendulumOnACart(Host& host) : painter_(host.painter()), jobs_(host.jobs()), rig_(world_, {0, kHigh, 0}), keeper_(rig_.numbers(), kStep) {
        build_room();
        build_shapes();
        remember();
    }
    ~PendulumOnACart() override {
        painter_.place_shapes({});
        std::ranges::for_each(shapes_, [&](ShapeHandle shape) { painter_.forget_shape(shape); });
        painter_.forget_textures(textures_), painter_.forget_textures(reliefs_);
    }
    PendulumOnACart(const PendulumOnACart&) = delete;
    PendulumOnACart& operator=(const PendulumOnACart&) = delete;

    View view() const override { return {{0.75, 1.75, 4.35}, {0.06, 1.5, 0}}; }

    void step() override {
        remember();
        ++steps_;
        const Does before = keeper_.does();
        rig_.push(keeper_.push(rig_.seen()));
        if (keeper_.does() == Does::balances) {
            quiet_ = before == Does::balances ? quiet_ + 1 : 0;
            if (static_cast<float>(quiet_) * kStep > kThrows[thrown_ % kThrows.size()].wait) {
                throw_ball(kThrows[thrown_ % kThrows.size()]);
            }
        } else if (keeper_.does() == Does::fallen && before == Does::balances) {
            ++falls_;
        }
        world_.step(kStep, &jobs_);
        farthest_ = std::max(farthest_, std::abs(rig_.seen().at));
    }

    void draw(Picture& picture, double share) override {
        std::ranges::for_each(kinds_, [](Kind& kind) { kind.things.clear(), kind.who.clear(); });
        eye_ = picture.camera.eye, who_ = 0;
        const auto now = [&](BodyId id, const Transform& before) { return between(before, world_.where(id), static_cast<float>(share)); };
        draw_room();
        draw_rail();
        const Transform cart = now(rig_.cart(), cart_), pole = now(rig_.pole(), pole_), rod = now(world_.limb(rig_.pole(), 0), rod_);
        draw_cart(cart);
        add(kPole, rod, kSteel);
        const Place knob = now(rig_.ball(), ball_).at;
        add(kBall, {knob, pole.turn}, kRed, CartAndPole::kBall);
        for (const Thrown& ball : balls_) {
            add(kBall, now(ball.id, ball.before), ball.heavy ? kIron : kRubber, ball.radius);
        }
        for (std::size_t i = 0; i < trail_.size(); ++i) {
            const float young = static_cast<float>(i) / kTrail;
            add(kSmallBall, {trail_[i], {}}, {.red = 0, .green = 0, .blue = 0, .shines = {1, 0.3F, 0.06F}}, 0.012F * young);
        }
        show();
    }

    std::uint64_t state() const override {
        const Seen seen = rig_.seen();
        std::uint64_t all = mix(mix(mix(mix(kNothingYet, seen.at), seen.speed), seen.angle), seen.spin);
        for (const Thrown& ball : balls_) {
            const Place at = world_.where(ball.id).at;
            all = mix(mix(mix(all, at.x), at.y), at.z);
        }
        return all;
    }

    std::string wrong() const override {
        if (farthest_ > CartAndPole::kReach - 0.02F && falls_ == 0) {
            return std::format("the cart ran {:.2f} m far, to the end of its rail", farthest_);
        }
        if (falls_ > thrown_ / kThrows.size()) {
            return "the pole fell though nothing heavy struck it";
        }
        if (thrown_ > 0 && thrown_ % kThrows.size() == 0 && quiet_ > 90 && falls_ < thrown_ / kThrows.size()) {
            return "the heavy ball did not throw the pole over";
        }
        if (constexpr int kUp = 420; steps_ == kUp && keeper_.does() != Does::balances) {
            return std::format("the pole is not up after {} steps, but at {:.2f}", kUp, rig_.seen().angle);
        }
        return {};
    }

private:
    enum Shape_ : std::size_t { kFloor, kWall, kPole, kBall, kSmallBall, kCartBox, kBlock, kAxle, kWheel, kRod, kPost, kBeam, kShapes };
    enum Layer : std::uint32_t { kPlanks, kConcrete, kLevel };
    struct Kind {
        std::vector<ShapeThing> things;
        std::vector<std::uint64_t> who;
    };
    struct Thrown {
        BodyId id;
        Transform before;
        float radius;
        bool heavy;
    };

    void build_room() {
        const std::array coverings{make_planks(), make_concrete(), make_level()};
        textures_ = painter_.keep_textures(std::array{coverings[0].image, coverings[1].image, coverings[2].image});
        reliefs_ = painter_.keep_reliefs(std::array{coverings[0].relief, coverings[1].relief, coverings[2].relief});
        Triangles room(2);
        room.box(kFloor, {-5, -0.25F, -1.6F}, {5, 0, 4}), room.box(kWall, {-5, 0, -1.85F}, {5, 3.6F, -1.6F});
        shapes_[kFloor] = painter_.keep_shape(room.shape(kFloor)), shapes_[kWall] = painter_.keep_shape(room.shape(kWall));
        rigid::Setup ground;
        ground.density = 0, ground.ground = room.ground();
        world_.add(ground);
    }
    void build_shapes() {
        constexpr Vec3 kCart = CartAndPole::kCart, kThin = CartAndPole::kPole;
        shapes_[kPole] = painter_.keep_shape(capsule(kThin.x, kThin.y, 32)), shapes_[kBall] = painter_.keep_shape(ball(64)), shapes_[kSmallBall] = painter_.keep_shape(ball(12));
        shapes_[kCartBox] = painter_.keep_shape(rounded_box({kCart.x, kCart.y * 0.62F, kCart.z * 0.8F}, 0.018F, 24)), shapes_[kBlock] = painter_.keep_shape(rounded_box({0.045F, 0.055F, 0.03F}, 0.012F, 24));
        shapes_[kAxle] = painter_.keep_shape(capsule(0.014F, 0.075F, 32)), shapes_[kWheel] = painter_.keep_shape(ring(0.026F, 0.012F, 48, 16));
        shapes_[kRod] = painter_.keep_shape(capsule(0.014F, kEnds, 32)), shapes_[kPost] = painter_.keep_shape(rounded_box({0.035F, static_cast<float>(kHigh) / 2 + 0.03F, 0.035F}, 0.008F, 24));
        shapes_[kBeam] = painter_.keep_shape(rounded_box({0.045F, 0.03F, 0.42F}, 0.008F, 24));
    }

    // Aims so that the ball gets to where the pole's end is now.
    void throw_ball(const Throw& how) {
        constexpr float kFlies = 0.42F;  // seconds
        const Place to = world_.where(rig_.ball()).at, from = to + Vec3{how.side * 2.9F, -0.35F, 0};
        rigid::Setup s{.solid = {.shape = rigid::Shape::ball, .half = {how.radius, how.radius, how.radius}}, .where = {from, {}}, .density = how.density};
        s.velocity = (to - from) * (1 / kFlies) + Vec3{0, 9.81F * kFlies / 2, 0}, s.bounce = how.density < 500 ? 0.6F : 0.1F, s.rolling = 0.02F;
        const BodyId id = world_.add(s);
        if (balls_.size() == 2 * kThrows.size()) {
            world_.remove(balls_.front().id);
            balls_.pop_front();
        }
        balls_.push_back({id, s.where, how.radius, how.density > 500});
        ++thrown_, quiet_ = 0;
    }
    void remember() {
        cart_ = world_.where(rig_.cart()), pole_ = world_.where(rig_.pole()), rod_ = world_.where(world_.limb(rig_.pole(), 0)), ball_ = world_.where(rig_.ball());
        std::ranges::for_each(balls_, [&](Thrown& ball) { ball.before = world_.where(ball.id); });
        trail_.push_back(ball_.at);
        if (trail_.size() > kTrail) {
            trail_.pop_front();
        }
    }

    void add(Shape_ shape, const Transform& at, const Surface& surface, float size = 1) {
        kinds_[shape].things.push_back({sized(placement(at, eye_), {size, size, size}), surface});
        kinds_[shape].who.push_back(++who_);
    }
    void draw_room() {
        add(kFloor, {}, {.red = 0.62F, .green = 0.6F, .blue = 0.58F, .rough = 0.7F});
        add(kWall, {}, {.red = 0.9F, .green = 0.9F, .blue = 0.92F, .rough = 0.9F});
    }
    void draw_rail() {
        const Quat lies = turn_about({0, 0, 1}, kQuarter);
        const double under = kHigh - static_cast<double>(CartAndPole::kCart.y) - 0.012;
        for (const double z : {-0.075, 0.075}) {
            add(kRod, {{0, under, z}, lies}, kSteel);
        }
        for (const double side : {-1.0, 1.0}) {
            const double x = side * static_cast<double>(kEnds);
            add(kPost, {{x, kHigh / 2 - 0.03, 0}, {}}, kDark), add(kBeam, {{x, 0.03, 0}, {}}, kDark);
            const std::array<std::array<float, 3>, 3> lamps{{{0.05F, 0.9F, 0.12F}, {1, 0.5F, 0.04F}, {1, 0.05F, 0.03F}}};  // it stands, it is on its way, it fell
            const std::size_t lit = keeper_.does() == Does::balances ? 0 : keeper_.does() == Does::fallen ? 2 : 1;
            for (std::size_t i = 0; i < lamps.size(); ++i) {
                const float shines = i == lit ? 1.0F : 0.02F;
                add(kBall, {{x, kHigh - 0.1 - 0.085 * static_cast<double>(i), 0.042}, {}}, {.red = 0, .green = 0, .blue = 0, .rough = 0.3F, .shines = {lamps[i][0] * shines, lamps[i][1] * shines, lamps[i][2] * shines}}, 0.02F);
            }
        }
    }
    void draw_cart(const Transform& cart) {
        const auto on = [&](Vec3 from_middle, Quat turn = {}) { return Transform{cart.at + turned(cart.turn, from_middle), cart.turn * turn}; };
        const Quat across = turn_about({1, 0, 0}, kQuarter);
        add(kCartBox, on({0, 0.012F, 0}), kDark);
        add(kBlock, on({0, 0, 0.125F}), kSteel);
        add(kAxle, on({0, 0, 0.18F}, across), kBrass);
        for (const float x : {-0.13F, 0.13F}) {
            for (const float z : {-0.075F, 0.075F}) {
                const Quat rolls = turn_about({0, 0, 1}, static_cast<float>(-cart.at.x) / 0.038F);
                add(kWheel, on({x, -0.034F, z}, rolls * across), kBrass);
            }
        }
    }
    void show() {
        groups_.clear();
        for (std::size_t i = 0; i < kShapes; ++i) {
            groups_.push_back({.shape = shapes_[i], .things = kinds_[i].things, .textures = textures_, .layer = i == kFloor ? kPlanks : i == kWall ? kConcrete : kLevel, .who = kinds_[i].who, .reliefs = reliefs_});
        }
        painter_.place_shapes(groups_);
    }

    Painter& painter_;
    Jobs& jobs_;
    rigid::World world_;
    CartAndPole rig_;
    PoleKeeper keeper_;
    TextureHandle textures_{}, reliefs_{};
    std::array<ShapeHandle, kShapes> shapes_{};
    std::array<Kind, kShapes> kinds_;
    std::vector<ShapeGroup> groups_;
    std::deque<Thrown> balls_;
    std::deque<Place> trail_;
    Transform cart_, pole_, rod_, ball_;
    Place eye_;
    std::uint64_t who_ = 0;
    std::size_t thrown_ = 0, falls_ = 0;
    float farthest_ = 0;
    int steps_ = 0, quiet_ = 0;
};

const SceneEntry kEntry{"Pendulum on a cart", "The cart keeps the pole upright. Two light balls strike it and it stays up; a heavy one throws it over, and it swings itself up again. The lamps on the posts are green while it stands.",
                        [](Host& host) { return std::make_unique<PendulumOnACart>(host); }};

}  // namespace

}  // namespace lab
