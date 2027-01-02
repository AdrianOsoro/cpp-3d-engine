// What holds bodies together, one kind beside the other: a rope bridge, a chain, a door, a windmill, a lift, a weight on a spring, and a board on ropes
// that are too weak. There are no cells.
#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <string>
#include <vector>

#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;
using rigid::JointId;
using rigid::JointKind;

namespace {

constexpr float kStep = 1.0F / 60;
constexpr Colour kStone{150, 150, 158}, kWood{200, 140, 80}, kRed{235, 90, 75}, kBlue{90, 150, 240}, kGreen{120, 205, 120}, kYellow{250, 205, 80}, kIron{95, 100, 112};
constexpr float kMill = 2, kLiftUp = 3, kDoorOpens = 1.9F;  // radians a second, metres, radians

class Joints final : public Scene {
public:
    explicit Joints(Host& host) : jobs_(host.jobs()), bodies_(host.painter()) {
        fixed({0, -0.5, 0}, {16, 0.5F, 8}, {105, 112, 104});
        build_bridge();
        build_chain();
        build_door();
        build_mill();
        build_lift();
        build_spring();
        build_weak_board();
    }
    View view() const override { return {{0.5, 5.6, 17.5}, {-0.2, 2.6, 0}}; }

    void step() override {
        for (Shown& s : shown_) {
            s.before = world_.where(s.id);
        }
        if (++steps_ == kBlow) {
            world_.push(ram_, {0, 0, -9 * world_.mass(ram_)});
        }
        if (steps_ == kLiftStarts) {
            world_.set_motor(lift_, {.speed = 1, .strength = 9000});
        }
        world_.step(kStep, &jobs_);
        door_most_ = std::max(door_most_, std::abs(world_.measure(door_)));
        spring_low_ = std::min(spring_low_, world_.measure(spring_)), spring_high_ = std::max(spring_high_, steps_ > 60 ? world_.measure(spring_) : -9);
    }

    void draw(Picture& picture, double share) override {
        bodies_.begin();
        std::uint64_t who = 0;
        for (const Shown& s : shown_) {
            bodies_.draw(picture, s.solid, between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, false, ++who);
        }
        for (const Rope& rope : ropes_) {  // a rope has no body: it is drawn as a thin rod from end to end
            ++who;  // also for one that is torn, or those after it would take each other's numbers
            if (world_.alive(rope.joint)) {
                const auto end = [&](BodyId id, Vec3 on) {
                    const Shown& s = *std::ranges::find(shown_, id, &Shown::id);
                    const Transform now = between(s.before, world_.where(id), static_cast<float>(share));
                    return now.at + turned(now.turn, on);
                };
                const Place a = end(rope.a, rope.on_a), b = end(rope.b, rope.on_b);
                const Vec3 way = b - a;
                const float is = std::sqrt(dot(way, way));
                const Vec3 about = cross({0, 1, 0}, way * (1 / is));
                const float sine = std::sqrt(dot(about, about));
                const Quat turn = sine > 1e-4F ? turn_about(about * (1 / sine), std::atan2(sine, way.y / is)) : Quat{};
                bodies_.draw(picture, {.half = {0.025F, std::max(std::round(is * 50) / 100, 0.01F), 0.025F}}, {a + way * 0.5F, turn}, kYellow, false, who);
            }
        }
        bodies_.end();
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const Shown& s : shown_) {
            const Place at = world_.where(s.id).at;
            all = mix(mix(mix(all, at.x), at.y), at.z);
        }
        return all;
    }

    std::string wrong() const override {
        if (world_.measure(door_) < -kDoorOpens - 0.05F || world_.measure(door_) > 0.05F) {
            return std::format("the door is at {:.2f}", world_.measure(door_));
        }
        for (const JointId id : bridge_) {
            if (!world_.alive(id)) {
                return "the bridge is torn";
            }
        }
        if (steps_ == kEnd) {
            const float turns = world_.spin(sails_).z, lifted = world_.measure(lift_);
            if (std::abs(turns - kMill) > 0.05F) {
                return std::format("the windmill turns by {:.2f} radians a second", turns);
            }
            if (std::abs(lifted - kLiftUp) > 0.03F || world_.where(load_).at.y < static_cast<double>(kLiftUp)) {
                return std::format("the lift is at {:.2f}, its load at {:.2f}", lifted, world_.where(load_).at.y);
            }
            if (door_most_ < 1) {
                return "nothing opened the door";
            }
            if (spring_low_ > -0.45F || spring_high_ < -0.1F) {
                return std::format("the weight on the spring went from {:.2f} to {:.2f}", spring_low_, spring_high_);
            }
            if (std::ranges::any_of(weak_, [&](JointId id) { return world_.alive(id); }) || world_.where(board_).at.y > 0.6) {
                return "the weak ropes held";
            }
            if (std::ranges::any_of(on_bridge_, [&](BodyId id) { return world_.where(id).at.y < 1; })) {
                return "a crate fell off the bridge";
            }
        }
        return {};
    }

private:
    static constexpr int kBlow = 90, kLiftStarts = 120, kEnd = 600;
    struct Shown {
        BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
    };
    struct Rope {
        JointId joint;
        BodyId a, b;
        Vec3 on_a, on_b;
    };

    BodyId put(const rigid::Solid& solid, Place at, float density, Colour colour) {
        rigid::Setup s;
        s.solid = solid, s.where = {at, {}}, s.density = density;
        const BodyId id = world_.add(s);
        shown_.push_back({id, solid, colour, s.where});
        return id;
    }
    BodyId fixed(Place at, Vec3 half, Colour colour) { return put({.half = half}, at, 0, colour); }
    BodyId box(Place at, Vec3 half, Colour colour, float density = 300) { return put({.half = half}, at, density, colour); }
    JointId rope(BodyId a, Vec3 on_a, BodyId b, Vec3 on_b, float breaks) {  // as long as it is now
        rigid::JointSetup s{.kind = JointKind::rope, .a = a, .b = b, .at = world_.where(a).at + on_a, .end = world_.where(b).at + on_b};
        const Vec3 way = s.end - s.at;
        s.high = std::sqrt(dot(way, way)), s.breaks = breaks, s.touch = true;
        const JointId id = world_.connect(s);
        ropes_.push_back({id, a, b, on_a, on_b});
        return id;
    }

    // Planks on hinges between two blocks of stone, with crates that fall on it.
    void build_bridge() {
        constexpr int kPlanks = 10;
        const BodyId left = fixed({-5, 1.2, -5}, {0.7F, 1.2F, 1}, kStone), right = fixed({1.4, 1.2, -5}, {0.7F, 1.2F, 1}, kStone);
        BodyId last = left;
        for (int i = 0; i <= kPlanks; ++i) {
            const float x = -4.3F + static_cast<float>(i) * 0.5F;
            const BodyId next = i == kPlanks ? right : box({static_cast<double>(x) + 0.25, 2.3, -5}, {0.235F, 0.05F, 0.8F}, kWood);
            bridge_.push_back(world_.connect({.kind = JointKind::hinge, .a = last, .b = next, .at = {static_cast<double>(x), 2.3, -5}, .axis = {0, 0, 1}}));
            last = next;
        }
        for (int i = 0; i < 3; ++i) {
            on_bridge_.push_back(box({-2.3 + i * 0.6, 3.4 + i * 0.5, -5}, {0.25F, 0.25F, 0.25F}, kBlue, 200));
        }
    }
    void build_chain() {
        BodyId last = fixed({-9.7, 5.4, -1}, {0.12F, 0.12F, 0.9F}, kIron);
        for (int i = 0; i < 9; ++i) {
            const double x = -9.5 + i * 0.36;
            rigid::Setup s;
            s.solid = {.shape = rigid::Shape::capsule, .half = {0.06F, 0.12F, 0}}, s.where = {{x, 5.4, -1}, turn_about({0, 0, 1}, 1.5707963F)}, s.density = 2000;
            const BodyId link = world_.add(s);
            shown_.push_back({link, s.solid, kIron, s.where});
            world_.connect({.kind = JointKind::ball, .a = last, .b = link, .at = {x - 0.18, 5.4, -1}});
            last = link;
        }
        const BodyId ball = put({.shape = rigid::Shape::ball, .half = {0.45F, 0.45F, 0.45F}}, {-5.9, 5.4, -1}, 300, kRed);
        world_.connect({.kind = JointKind::ball, .a = last, .b = ball, .at = {-6.35, 5.4, -1}});
    }
    void build_door() {
        const BodyId post = fixed({-4.6, 1.2, 1}, {0.12F, 1.2F, 0.12F}, kStone);
        fixed({-2.3, 1.2, 1}, {0.12F, 1.2F, 0.12F}, kStone), fixed({-3.45, 2.52, 1}, {1.27F, 0.12F, 0.12F}, kStone);
        const BodyId door = box({-3.45, 1.15, 1}, {0.98F, 1.1F, 0.05F}, kWood);
        rigid::JointSetup s{.kind = JointKind::hinge, .a = post, .b = door, .at = {-4.45, 1.15, 1}, .axis = {0, -1, 0}};
        s.low = -kDoorOpens, s.high = 0;
        s.motor = {.speed = 0, .strength = 4};  // the hinge is a little stiff
        door_ = world_.connect(s);
        ram_ = put({.shape = rigid::Shape::ball, .half = {0.3F, 0.3F, 0.3F}}, {-2.95, 0.3, 4.5}, 400, kRed);
    }
    void build_mill() {
        const BodyId tower = fixed({2.7, 1.5, 0}, {0.35F, 1.5F, 0.35F}, kStone);
        sails_ = box({2.7, 2.6, 0.5}, {0.12F, 1.5F, 0.05F}, kGreen);
        const BodyId across = box({2.7, 2.6, 0.62}, {1.5F, 0.12F, 0.05F}, kGreen);
        world_.connect({.kind = JointKind::weld, .a = sails_, .b = across, .at = {2.7, 2.6, 0.56}});
        rigid::JointSetup s{.kind = JointKind::hinge, .a = tower, .b = sails_, .at = {2.7, 2.6, 0.45}, .axis = {0, 0, 1}};
        s.motor = {.speed = kMill, .strength = 120};
        world_.connect(s);
    }
    void build_lift() {
        const BodyId post = fixed({5.4, 2.2, -0.9}, {0.15F, 2.2F, 0.15F}, kIron);
        const BodyId deck = box({5.4, 0.1, 0.2}, {0.9F, 0.08F, 0.9F}, kYellow);
        load_ = box({5.4, 0.6, 0.2}, {0.4F, 0.4F, 0.4F}, kBlue);
        rigid::JointSetup s{.kind = JointKind::slider, .a = post, .b = deck, .at = {5.4, 0.1, -0.75}, .axis = {0, 1, 0}};
        s.low = 0, s.high = kLiftUp;
        lift_ = world_.connect(s);
    }
    void build_spring() {
        const BodyId beam = fixed({7.4, 4.4, 0}, {0.7F, 0.12F, 0.2F}, kIron), weight = box({7.4, 3.2, 0}, {0.4F, 0.4F, 0.4F}, kRed, 800);
        rigid::JointSetup s{.kind = JointKind::slider, .a = beam, .b = weight, .at = {7.4, 3.2, 0}, .axis = {0, 1, 0}};
        s.spring = {.hertz = 1, .damping = 0.02F, .rest = 0};
        spring_ = world_.connect(s);
        ropes_.push_back({spring_, beam, weight, {0, -0.12F, 0}, {0, 0.4F, 0}});
    }
    // Four ropes carry the board, but not the board and what falls on it.
    void build_weak_board() {
        const BodyId roof = fixed({9.8, 4.6, 0}, {1.3F, 0.1F, 0.9F}, kIron);
        board_ = box({9.8, 2, 0}, {1.1F, 0.08F, 0.7F}, kWood);
        const float carries = world_.mass(board_) * 9.81F;
        for (const Vec3 corner : {Vec3{-1, 0, -0.6F}, Vec3{1, 0, -0.6F}, Vec3{-1, 0, 0.6F}, Vec3{1, 0, 0.6F}}) {
            weak_.push_back(rope(roof, corner + Vec3{0, -0.1F, 0}, board_, corner + Vec3{0, 0.08F, 0}, carries));
        }
        box({10, 3.9, 0.1}, {0.35F, 0.35F, 0.35F}, kBlue, 900);
    }

    Jobs& jobs_;
    Bodies bodies_;
    rigid::World world_;
    std::vector<Shown> shown_;
    std::vector<Rope> ropes_;
    std::vector<JointId> bridge_, weak_;
    std::vector<BodyId> on_bridge_;
    BodyId ram_, sails_, load_, board_;
    JointId door_, lift_, spring_;
    float door_most_ = 0, spring_low_ = 0, spring_high_ = -9;
    int steps_ = 0;
};

const SceneEntry kEntry{"Joints", "Bodies that hold on to each other. Crates lie on a bridge of planks, a chain swings with a ball, a ball knocks a door open, a windmill turns, a lift goes up with its load, a weight bobs on a spring, and the ropes of the board on the right are too weak.",
                        [](Host& host) { return std::make_unique<Joints>(host); }};

}  // namespace

}  // namespace lab
