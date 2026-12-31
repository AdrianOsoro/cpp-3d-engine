// Places that notice who comes and goes: a gate that opens by itself, a finish line, a pen that counts, and a line that a shot crosses within a
// fraction of a step. There are no cells.
#include "engine/rigid/effects/zones.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;
using rigid::JointKind;
using rigid::ZoneId;

namespace {

constexpr float kStep = 1.0F / 60, kBall = 0.5F, kShot = 0.15F;
constexpr Colour kStone{150, 150, 158}, kWood{200, 140, 80}, kIron{95, 100, 112}, kGreen{90, 225, 110}, kRed{235, 90, 75}, kYellow{250, 205, 80}, kBlue{90, 150, 240}, kDark{60, 62, 70};

class ZonesScene final : public Scene {
public:
    explicit ZonesScene(Host& host) : jobs_(host.jobs()), bodies_(host.painter()) {
        fixed({0, -0.5, 0}, {15, 0.5F, 9}, {105, 112, 104});
        build_gate();
        for (const double z : {-1.4, 1.4}) {
            fixed({1.5, 0.9, z}, {0.1F, 0.9F, 0.1F}, kIron);  // the posts of the finish line
        }
        finish_ = zones_.add({.half = {0.02F, 0.9F, 1.3F}}, {{1.5, 0.9, 0}, {}});
        build_pen();
        fixed({-9, 0.6, -5}, {0.8F, 0.6F, 0.5F}, kIron);  // what shoots
        fixed({9, 1.2, -5}, {0.5F, 1.2F, 1.5F}, kWood);   // and what stops it
        for (const double z : {-5.9, -4.1}) {
            fixed({0, 0.9, z}, {0.08F, 0.9F, 0.08F}, kIron);
        }
        line_ = zones_.add({.half = {0.02F, 0.9F, 0.8F}}, {{0, 0.9, -5}, {}});
    }
    View view() const override { return {{1, 6.2, 13}, {1.6, 0, -1.2}}; }

    void step() override {
        for (Shown& s : shown_) {
            s.before = world_.where(s.id);
        }
        if (steps_ % kEachBall == 0) {
            send_ball();
        }
        if (steps_ % kEachShot == kEachShot / 2) {
            shoot();
        }
        ++steps_;
        world_.step(kStep, &jobs_);
        for (const rigid::ZoneEvent& e : zones_.look(world_)) {
            if (e.comes && e.zone == finish_) {
                ++crossed_, crossed_at_ = steps_;
            } else if (e.comes && e.zone == line_) {
                ++shots_seen_, shot_at_ = steps_;
            } else if (e.zone == before_gate_) {
                const bool open = !zones_.inside(before_gate_).empty();
                world_.set_motor(gate_, {.speed = open ? 5.0F : -2.0F, .strength = 6000});
            }
        }
    }

    void draw(Picture& picture, double share) override {
        bodies_.begin();
        std::uint64_t who = 0;
        for (const Shown& s : shown_) {
            bodies_.draw(picture, s.solid, between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, false, s.name);
        }
        const auto lamp = [&](Place at, bool on, Colour colour) { bodies_.draw(picture, {.shape = rigid::Shape::ball, .half = {0.16F, 0, 0}}, {at, {}}, on ? colour : kDark, false, kLamps + who++); };
        for (const double z : {-1.4, 1.4}) {
            lamp({1.5, 1.98, z}, steps_ - crossed_at_ < kFlash, kGreen);
        }
        for (const double z : {-5.9, -4.1}) {
            lamp({0, 1.98, z}, steps_ - shot_at_ < kFlash, kRed);
        }
        for (std::size_t i = 0; i < kMostBalls; ++i) {
            lamp({5.4 + static_cast<double>(i) * 0.5, 0.96, -2.1}, i < zones_.inside(pen_).size(), kYellow);
        }
        bodies_.end();
        for (const ZoneId id : {before_gate_, finish_, pen_, line_}) {
            const Place at = zones_.where(id).at;
            const Vec3 half = id == before_gate_ ? kBeforeGate : id == pen_ ? kPen : Vec3{0.02F, 0.9F, id == finish_ ? 1.3F : 0.8F};
            picture.lines.box(at + half * -1, at + half, zones_.inside(id).empty() ? kBlue : kGreen);
        }
    }

    std::uint64_t state() const override {
        std::uint64_t all = mix(mix(kNothingYet, crossed_), shots_seen_);
        for (const Shown& s : shown_) {
            const Place at = world_.where(s.id).at;
            all = mix(mix(mix(all, at.x), at.y), at.z);
        }
        return all;
    }

    std::string wrong() const override {
        if (shots_seen_ != shots_ && steps_ - fired_at_ > 2) {  // it flies for two steps before it is there
            return std::format("{} of {} shots were noticed", shots_seen_, shots_);
        }
        std::size_t beyond = 0, in_pen = 0;
        for (const BodyId id : balls_) {
            const double x = world_.where(id).at.x;
            beyond += x > 1.5 - 0.52 ? 1 : 0;
            in_pen += x > 5 ? 1 : 0;
        }
        if (static_cast<std::size_t>(crossed_) != gone_ + beyond && steps_ - crossed_at_ > 1) {
            return std::format("{} balls are beyond the finish line, {} were noticed", gone_ + beyond, crossed_);
        }
        if (zones_.inside(pen_).size() < in_pen) {
            return std::format("{} balls lie in the pen, {} are counted", in_pen, zones_.inside(pen_).size());
        }
        if (steps_ == kEnd && crossed_ < 3) {
            return std::format("only {} balls came through the gate", crossed_);
        }
        return {};
    }

private:
    static constexpr int kEachBall = 180, kEachShot = 120, kFlash = 30, kEnd = 900;
    static constexpr std::size_t kMostBalls = 6;
    static constexpr std::uint64_t kLamps = 1'000'000;  // the names of lamps begin here
    static constexpr Vec3 kBeforeGate{2, 1, 1.2F}, kPen{1.7F, 0.6F, 1.7F};
    struct Shown {
        BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
        std::uint64_t name;
    };

    BodyId put(const rigid::Setup& s, Colour colour) {
        const BodyId id = world_.add(s);
        shown_.push_back({id, s.solid, colour, s.where, ++names_});
        return id;
    }
    void remove(BodyId id) {
        world_.remove(id);
        std::erase_if(shown_, [&](const Shown& s) { return s.id == id; });
    }
    BodyId fixed(Place at, Vec3 half, Colour colour) {
        rigid::Setup s{.solid = {.half = half}, .where = {at, {}}};
        s.density = 0;
        return put(s, colour);
    }

    void build_gate() {
        const BodyId post = fixed({-4, 1.6, -1.6}, {0.2F, 1.6F, 0.2F}, kStone);
        fixed({-4, 1.6, 1.6}, {0.2F, 1.6F, 0.2F}, kStone);
        fixed({-4, 0.7, -2.7}, {0.15F, 0.7F, 0.9F}, kStone), fixed({-4, 0.7, 2.7}, {0.15F, 0.7F, 0.9F}, kStone);
        rigid::Setup s{.solid = {.half = {0.08F, 0.75F, 1.35F}}, .where = {{-4, 0.77, 0}, {}}};
        s.density = 400;
        const BodyId gate = put(s, kWood);
        rigid::JointSetup slider{.kind = JointKind::slider, .a = post, .b = gate, .at = {-4, 0.77, -1.4}, .axis = {0, 1, 0}};
        slider.low = 0, slider.high = 1.6F;
        gate_ = world_.connect(slider);
        before_gate_ = zones_.add({.half = kBeforeGate}, {{-4.4, 1, 0}, {}});
    }
    void build_pen() {
        fixed({6.65, 0.4, -2.1}, {1.9F, 0.4F, 0.1F}, kStone), fixed({6.65, 0.4, 2.1}, {1.9F, 0.4F, 0.1F}, kStone), fixed({8.65, 0.4, 0}, {0.1F, 0.4F, 2.2F}, kStone);
        pen_ = zones_.add({.half = kPen}, {{6.8, 0.6, 0}, {}});
    }
    void send_ball() {
        if (balls_.size() == kMostBalls) {
            gone_ += 1;
            remove(balls_.front());
            balls_.erase(balls_.begin());
        }
        const double aside = static_cast<double>(steps_ / kEachBall % 3 - 1) * 0.3;
        rigid::Setup s{.solid = {.shape = rigid::Shape::ball, .half = {kBall, 0, 0}}, .where = {{-13, static_cast<double>(kBall), aside}, {}}, .velocity = {5, 0, 0}, .spin = {0, 0, -5 / kBall}};
        s.density = 300, s.rolling = 0.01F;
        balls_.push_back(put(s, std::array{kRed, kYellow, kBlue}[static_cast<std::size_t>(steps_ / kEachBall % 3)]));
    }
    void shoot() {
        if (shot_) {
            remove(*shot_);
        }
        rigid::Setup s{.solid = {.shape = rigid::Shape::ball, .half = {kShot, 0, 0}}, .where = {{-8, 1, -5}, {}}, .velocity = {300, 0, 0}};
        s.density = 1000;
        shot_ = put(s, kRed);
        ++shots_, fired_at_ = steps_;
    }

    Jobs& jobs_;
    Bodies bodies_;
    rigid::World world_;
    rigid::Zones zones_;
    std::vector<Shown> shown_;
    std::vector<BodyId> balls_;
    std::optional<BodyId> shot_;
    rigid::JointId gate_;
    ZoneId before_gate_, finish_, pen_, line_;
    std::uint64_t names_ = 0;
    std::size_t gone_ = 0;
    int steps_ = 0, crossed_ = 0, shots_ = 0, shots_seen_ = 0, fired_at_ = 0, crossed_at_ = -kFlash, shot_at_ = -kFlash;
};

const SceneEntry kEntry{"Zones", "Places in the air that notice who comes and goes, drawn as frames: green while someone is inside. The gate opens for each ball by itself, the finish line lights up, the pen counts its balls with lamps. Behind, a shot at 300 metres a second crosses its line within a fraction of a step, and is seen all the same.",
                        [](Host& host) { return std::make_unique<ZonesScene>(host); }};

}  // namespace

}  // namespace lab
