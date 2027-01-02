// People that fall: down a flight of stairs, off a roof into a heap, struck by a ball, and held up by a rope. They are drawn as the wooden figures that
// artists use. There are no cells.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <vector>

#include "engine/rigid/people/doll.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/noises.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;

namespace {

constexpr float kStep = 1.0F / 60, kQuarter = 1.5707963F;
constexpr Colour kFloor{118, 124, 118}, kStone{176, 172, 164}, kRed{225, 80, 65}, kYellow{240, 195, 80}, kIron{70, 74, 84};
constexpr std::array<Colour, 5> kWoods{{{222, 184, 135}, {196, 146, 96}, {168, 112, 70}, {232, 204, 160}, {140, 90, 60}}};
constexpr int kRound = 1500;  // steps
constexpr float kEdge = 0.022F;  // how round a figure's boxes are, in metres, where they are thick enough

// Every part of the figures as a shape; those of one bone and size are drawn together.
class Figures {
public:
    Figures(Painter& painter, const rigid::DollPlan& plan) : painter_(painter), plan_(plan) {
        for (const rigid::Bone& bone : plan.bones) {
            const Vec3 h = bone.solid.half;
            parts_.push_back({.shape = painter.keep_shape(bone.solid.shape == rigid::Shape::capsule ? capsule(h.x, h.y, 32) : rounded_box(h, std::min({kEdge, h.x, h.y, h.z}), 24)), .things = {}, .who = {}});
        }
        knob_.shape = painter.keep_shape(ball(24));
    }
    ~Figures() {
        for (const Part& part : parts_) {
            painter_.forget_shape(part.shape);
        }
        painter_.forget_shape(knob_.shape);
    }
    Figures(const Figures&) = delete;
    Figures& operator=(const Figures&) = delete;

    void begin() {
        for (Part& part : parts_) {
            part.things.clear(), part.who.clear();
        }
        knob_.things.clear(), knob_.who.clear();
    }
    void draw(const Picture& picture, std::size_t bone, const Transform& at, Colour colour, std::uint64_t who) {
        const auto linear = [](std::uint8_t c) { return std::pow(static_cast<float>(c) / 255, 2.2F); };
        const Surface wood{.red = linear(colour.red), .green = linear(colour.green), .blue = linear(colour.blue), .rough = 0.42F};
        parts_[bone].things.push_back({placement(at, picture.camera.eye), wood});
        parts_[bone].who.push_back(who);
        const rigid::Bone& b = plan_.bones[bone];
        if (b.on < 0) {
            return;
        }
        const Vec3 h = b.solid.half;
        const float wide = b.solid.shape == rigid::Shape::capsule ? h.x * 1.06F : std::min({h.x, h.y, h.z}) * 1.15F;
        const Transform joint{at.at + turned(at.turn, b.joint.at - Place{} - b.middle), at.turn};
        knob_.things.push_back({sized(placement(joint, picture.camera.eye), {wide, wide, wide}), {.red = wood.red * 0.45F, .green = wood.green * 0.42F, .blue = wood.blue * 0.4F, .rough = 0.3F}});
        knob_.who.push_back(who + (std::uint64_t{1} << 32));
    }
    std::vector<ShapeGroup> groups() const {
        std::vector<ShapeGroup> all{{.shape = knob_.shape, .things = knob_.things, .who = knob_.who}};
        for (const Part& part : parts_) {
            all.push_back({.shape = part.shape, .things = part.things, .who = part.who});
        }
        return all;
    }

private:
    struct Part {
        ShapeHandle shape{};
        std::vector<ShapeThing> things;
        std::vector<std::uint64_t> who;
    };
    Painter& painter_;
    const rigid::DollPlan& plan_;
    std::vector<Part> parts_;
    Part knob_;
};

class FallingPeople final : public Scene {
public:
    explicit FallingPeople(Host& host) : jobs_(host.jobs()), bodies_(host.painter()), figures_(host.painter(), plan_), noises_(host) { begin(); }
    View view() const override { return {{0.9, 3.8, 10.8}, {-0.7, 1.45, 0}}; }

    void step() override {
        if (steps_ == kRound) {
            begin();
        }
        for (Shown& s : shown_) {
            s.before = world_.where(s.id);
        }
        for (Figure& figure : people_) {
            for (std::size_t i = 0; i < figure.before.size(); ++i) {
                figure.before[i] = world_.where(figure.doll.bones[i]);
            }
        }
        ++steps_;
        if (steps_ > 60 && steps_ % 12 == 0 && steps_ < 60 + 12 * 14) {
            const int i = steps_ / 12;
            let_fall({4.2 + 0.35 * (i % 3), 5.5, -2.6 + 0.3 * (i % 4)}, turn_about(unit({0.8F, 0.3F * static_cast<float>(i % 5), 1}), 1.1F * static_cast<float>(i)), {});
        }
        world_.step(kStep, &jobs_);
        noises_.knocks(world_, [this](rigid::BodyId id) { return world_.mass(id) == 0 ? Matter::stone : Matter::wood; });
        for (const Figure& figure : people_) {
            opened_ = std::max(opened_, opens(figure.doll));
        }
    }

    void draw(Picture& picture, double share) override {
        bodies_.begin(), figures_.begin();
        std::uint64_t who = 0;
        for (const Shown& s : shown_) {
            bodies_.draw(picture, s.solid, between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, false, ++who);
        }
        for (const Figure& figure : people_) {
            for (std::size_t i = 0; i < figure.before.size(); ++i) {
                figures_.draw(picture, i, between(figure.before[i], world_.where(figure.doll.bones[i]), static_cast<float>(share)), figure.colour, ++who);
            }
        }
        draw_rope(picture, static_cast<float>(share), ++who);
        groups_ = figures_.groups();
        bodies_.end(groups_);
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const Figure& figure : people_) {
            for (const BodyId bone : figure.doll.bones) {
                const Transform& t = world_.where(bone);
                all = mix(mix(mix(mix(all, t.at.x), t.at.y), t.at.z), t.turn.w);
            }
        }
        return all;
    }

    std::string wrong() const override {
        if (opened_ > 0.1F) {
            return std::format("a joint opened by {:.0f} mm", opened_ * 1000);
        }
        for (const Figure& figure : people_) {
            for (const BodyId bone : figure.doll.bones) {
                if (const Place at = world_.where(bone).at; at.y < 0) {
                    return std::format("a bone lies under the floor: {:.2f} {:.2f} {:.2f}", at.x, at.y, at.z);
                }
            }
        }
        return {};
    }

private:
    struct Shown {
        BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
    };
    struct Figure {
        rigid::Doll doll;
        Colour colour;
        std::vector<Transform> before;
    };

    void begin() {
        world_ = rigid::World{};
        shown_.clear(), people_.clear();
        steps_ = 0, opened_ = 0;
        fixed({0, -0.5, 0}, {11, 0.5F, 7}, kFloor);
        for (int i = 0; i < 14; ++i) {  // stairs down to the south
            fixed({-5.5, 0.085 * (i + 1), 2.6 - 0.3 * i}, {1.6F, 0.085F * static_cast<float>(i + 1), 0.15F}, kStone);
        }
        fixed({-5.5, 1.19, -3.05}, {1.6F, 1.19F, 1.6F}, kStone);
        let_fall({-6.2, 2.4, -1.9}, looking(2 * kQuarter), {0.2F, 0, 2.6F});
        let_fall({-5.2, 2.4, -2.7}, looking(0), {0, 1.5F, 3.4F});
        let_fall({-4.6, 2.4, -3.6}, looking(kQuarter), {-0.3F, 0.5F, 4});
        // One stands in the way of a ball.
        let_fall({0.6, 0, 1.2}, looking(-kQuarter), {});
        const BodyId ball = put({.shape = rigid::Shape::ball, .half = {0.35F, 0.35F, 0.35F}}, {5.4, 1.1, 1.2}, 250, kRed);
        world_.push(ball, Vec3{-9, 2.4F, 0} * world_.mass(ball));
        // And one hangs by the hand from a beam.
        fixed({-1.6, 2.25, -2.2}, {0.12F, 2.25F, 0.12F}, kIron);
        fixed({-0.6, 4.4, -2.2}, {1.1F, 0.1F, 0.12F}, kIron);
        const BodyId beam = shown_.back().id;
        let_fall({0, 1.95, -2.2}, looking(0.6F), {1.6F, 0, 1.2F});
        hand_ = people_.back().doll.bones[kLeftHand];
        world_.connect({.kind = rigid::JointKind::rope, .a = beam, .b = hand_, .at = Place{0, 4.3, -2.2}, .end = world_.where(hand_).at, .high = 1.65F});
    }
    static Quat looking(float turn) { return turn_about({0, 1, 0}, turn); }

    BodyId put(rigid::Solid solid, Place middle, float density, Colour colour) {
        rigid::Setup s{.solid = solid, .where = {middle, {}}};
        s.density = density;
        shown_.push_back({world_.add(s), solid, colour, s.where});
        return shown_.back().id;
    }
    void fixed(Place middle, Vec3 half, Colour colour) { put({.half = half}, middle, 0, colour); }
    void let_fall(Place feet, Quat turn, Vec3 velocity) {
        Figure figure{.doll = rigid::add(world_, plan_, {feet, turn}, velocity), .colour = kWoods[people_.size() % kWoods.size()], .before = {}};
        for (const BodyId bone : figure.doll.bones) {
            figure.before.push_back(world_.where(bone));
        }
        people_.push_back(std::move(figure));
    }
    float opens(const rigid::Doll& doll) const {
        float most = 0;
        for (std::size_t i = 0; i < doll.bones.size(); ++i) {
            const rigid::Bone& b = plan_.bones[i];
            if (b.on < 0) {
                continue;
            }
            const auto on = static_cast<std::size_t>(b.on);
            const Transform &one = world_.where(doll.bones[on]), &two = world_.where(doll.bones[i]);
            const Vec3 at = b.joint.at - Place{}, gap = one.at + turned(one.turn, at - plan_.bones[on].middle) - (two.at + turned(two.turn, at - b.middle));
            most = std::max(most, std::sqrt(dot(gap, gap)));
        }
        return most;
    }
    void draw_rope(Picture& picture, float share, std::uint64_t who) {
        const Figure& figure = people_[kHangs];
        const Place from{0, 4.3, -2.2}, to = between(figure.before[kLeftHand], world_.where(hand_), share).at;
        const Vec3 way = to - from;
        const float is = std::sqrt(dot(way, way));
        const Vec3 about = cross({0, 1, 0}, way * (1 / is));
        const float sine = std::sqrt(dot(about, about));
        const Quat turn = sine > 1e-4F ? turn_about(about * (1 / sine), std::atan2(sine, way.y / is)) : Quat{};
        bodies_.draw(picture, {.half = {0.018F, std::max(std::round(is * 50) / 100, 0.01F), 0.018F}}, {from + way * 0.5F, turn}, kYellow, false, who);
    }

    static constexpr std::size_t kLeftHand = 6, kHangs = 4;  // in the plan, and among the people
    const rigid::DollPlan plan_ = rigid::person();
    Jobs& jobs_;
    Bodies bodies_;
    Figures figures_;
    Noises noises_;
    rigid::World world_;
    std::vector<Shown> shown_;
    std::vector<Figure> people_;
    std::vector<ShapeGroup> groups_;
    BodyId hand_;
    float opened_ = 0;
    int steps_ = 0;
};

const SceneEntry kEntry{"Falling people", "Sixteen bones each, held together by joints that bend only as far as ours do. Three run off the top of some stairs, a ball strikes one who stands in its way, one hangs from a rope by the hand, and a dozen fall into a heap. After 25 seconds it begins anew.",
                        [](Host& host) { return std::make_unique<FallingPeople>(host); }};

}  // namespace

}  // namespace lab
