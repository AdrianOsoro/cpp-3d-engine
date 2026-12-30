// A square at dusk, all of whose things are made as a text says: lamps, benches and a chairoplane, see things/prefab.hpp. What a chair tells when it passes
// is an event, and the lamps take on its colour. Tab shows any one of the things, with a knob for each number that it has.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "engine/things/family.hpp"
#include "engine/things/prefab.hpp"
#include "engine/things/systems.hpp"
#include "engine/tools/lab/dusk.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/triangles.hpp"
#include "engine/view/coverings.hpp"
#include "engine/view/thing_knobs.hpp"

namespace lab {

using namespace engine;

namespace {

enum class Form : std::uint32_t { ball, box, pole, cone, ring, kCount };
struct Look {
    Form form = Form::box;
    Vec3 size{0.5F, 0.5F, 0.5F}, colour{0.5F, 0.5F, 0.5F};
    float rough = 0.6F, metal = 0, shines = 0;
};
struct Glow {
    Vec3 colour{1, 0.72F, 0.4F};
    float bright = 3, reach = 7;
};
struct Spins { float speed = 0.8F; };  // radians a second, about what it hangs on
struct Tells { Vec3 colour{1, 1, 1}; };
struct Listens { Vec3 own{1, 0.72F, 0.4F}; };
struct Passed { Vec3 colour; };  // an event

constexpr std::string_view kText = R"(
prefab lamp
  pose
  look form=pole size=0.045,1.5,0.045 colour=0.05,0.06,0.07 rough=0.4 metal=1
  part foot
    pose
    before
    look form=cone size=0.17,0.2,0.17 colour=0.05,0.06,0.07 rough=0.4 metal=1
    hangs on=@root at=0,-1.4,0
  part hat
    pose
    before
    look form=cone size=0.3,0.12,0.3 colour=0.05,0.06,0.07 rough=0.4 metal=1
    hangs on=@root at=0,1.86,0
  part glass
    pose
    before
    look form=ball size=0.17,0.2,0.17 colour=0,0,0 shines=2.2
    glow bright=9 reach=10
    listens
    hangs on=@root at=0,1.62,0

prefab bench
  pose
  look size=0.9,0.03,0.22 colour=0.36,0.17,0.07 rough=0.5
  part back
    pose
    look size=0.9,0.24,0.025 colour=0.36,0.17,0.07 rough=0.5
    before
    hangs on=@root at=0,0.27,-0.24
  part left
    pose
    before
    look form=box size=0.03,0.22,0.2 colour=0.05,0.06,0.07 rough=0.4 metal=1
    hangs on=@root at=-0.72,-0.24,0
  part right
    pose
    before
    look form=box size=0.03,0.22,0.2 colour=0.05,0.06,0.07 rough=0.4 metal=1
    hangs on=@root at=0.72,-0.24,0

prefab chair                          # its middle is that of the chain; whoever sits in it looks to -z
  pose
  before
  look form=pole size=0.012,1.4,0.012 colour=0.6,0.6,0.62 rough=0.3 metal=1
  part seat
    pose
    before
    look size=0.25,0.035,0.22 colour=0.8,0.1,0.06 rough=0.3
    tells colour=1,0.12,0.06
    hangs on=@root at=0,-1.42,0
  part back
    pose
    before
    look size=0.25,0.2,0.03 colour=0.8,0.1,0.06 rough=0.3
    hangs on=@seat at=0,0.21,0.2
  part bar
    pose
    before
    look form=pole size=0.018,0.25,0.018 colour=0.8,0.55,0.12 rough=0.3 metal=1
    hangs on=@seat at=0,0.24,-0.2 turn=0,0,0.7071,0.7071
prefab blue_chair from chair
  part seat
    look colour=0.05,0.2,0.8
    tells colour=0.1,0.35,1
  part back
    look colour=0.05,0.2,0.8
prefab green_chair from chair
  part seat
    look colour=0.06,0.5,0.12
    tells colour=0.15,1,0.25
  part back
    look colour=0.06,0.5,0.12

prefab chairoplane
  pose
  look form=pole size=0.22,2.6,0.22 colour=0.75,0.7,0.6 rough=0.5
  part foot
    pose
    before
    look form=pole size=1.5,0.12,1.5 colour=0.5,0.08,0.06 rough=0.4
    hangs on=@root at=0,-2.48,0
  part roof
    pose
    before
    look form=cone size=2.7,0.7,2.7 colour=0.62,0.09,0.06 rough=0.45
    spins speed=0.9
    hangs on=@root at=0,2.5,0
  part rim
    pose
    before
    look form=ring size=2.62,2.62,2.62 colour=0.8,0.55,0.12 rough=0.3 metal=1
    hangs on=@roof at=0,-0.68,0
  part a is chair
    hangs on=@roof at=3.15,-1.93,0 turn=0,0,0.2588,0.9659
  part b is blue_chair
    hangs on=@roof at=0,-1.93,3.15 turn=-0.183,-0.683,0.183,0.683
  part c is green_chair
    hangs on=@roof at=-3.15,-1.93,0 turn=0.2588,0.9659,0,0
  part d is blue_chair
    hangs on=@roof at=0,-1.93,-3.15 turn=0.183,0.683,0.183,0.683
)";

Shape make_form(Form form) {
    constexpr float kTurn = 2 * std::numbers::pi_v<float>;
    switch (form) {
        case Form::ball: return ball(48);
        case Form::box: return rounded_box({1, 1, 1}, 0.06F, 16);
        case Form::ring: return ring(1, 0.03F, 96, 12);
        case Form::pole:  // its sides, and round edges to flat ends
            return bent(48, 12, [=](float round, float down) {
                const float a = down * std::numbers::pi_v<float>, wide = std::pow(std::max(std::sin(a), 0.0F), 0.1F), high = std::copysign(std::pow(std::abs(std::cos(a)), 0.1F), std::cos(a));
                return Vec3{wide * std::cos(round * kTurn), high, -wide * std::sin(round * kTurn)};
            });
        default:  // a cone with its point up, and a flat bottom
            return bent(48, 16, [=](float round, float down) {
                const float wide = down < 0.85F ? down / 0.85F : (1 - down) / 0.15F, high = down < 0.85F ? 1 - 2 * down / 0.85F : -1;
                return Vec3{wide * std::cos(round * kTurn), high, -wide * std::sin(round * kTurn)};
            });
    }
}

class SquareFromAText final : public Scene {
public:
    explicit SquareFromAText(Host& host) : jobs_(host.jobs()), painter_(host.painter()), prefabs_(describe(kinds_), kText) {
        const std::array<Covering, 1> floor{make_stones()};
        textures_ = painter_.keep_textures(std::array{floor[0].image}), reliefs_ = painter_.keep_reliefs(std::array{floor[0].relief});
        Triangles ground(1);
        ground.box(0, {-16, -0.3F, -13}, {16, 0, 11});
        floor_ = painter_.keep_shape(ground.shape(0));
        for (std::size_t form = 0; form < kForms; ++form) {
            forms_[form] = painter_.keep_shape(make_form(static_cast<Form>(form)));
        }
        prefabs_.make(things_, "chairoplane", {{0, 2.6, -2}, {}});
        for (int i = 0; i < 6; ++i) {
            const float round = (static_cast<float>(i) + 0.5F) * std::numbers::pi_v<float> / 3;
            const Place at{7.4 * static_cast<double>(std::sin(round)), 1.5, -2 - 6.4 * static_cast<double>(std::cos(round))};
            prefabs_.make(things_, "lamp", {at, {}}, i == 2 ? "part glass; glow reach=13" : "");
        }
        prefabs_.make(things_, "bench", posed({-4.4, 0.46, 5.2}, 0.45F)), prefabs_.make(things_, "bench", posed({4.4, 0.46, 5.2}, -0.45F), "look colour=0.1,0.25,0.12; part back; look colour=0.1,0.25,0.12");
        family_.follow(things_, jobs_), remember(things_, jobs_);
        things_.each<const Look>([&](Thing thing, const Look&) { all_.push_back(thing); });
        systems_.add<const Pose, const Drives, Before>("remember", [](Things& things, Jobs& jobs, float) { remember(things, jobs); });
        systems_.add<const Spins, Hangs>("spin", [](Things& things, Jobs& jobs, float seconds) {
            things.each<const Spins, Hangs>(jobs, [seconds](const Spins& spins, Hangs& hangs) { hangs.where.turn = evened(hangs.where.turn * turn_about({0, 1, 0}, spins.speed * seconds)); });
        });
        systems_.add_alone("follow", [this](Things& things, Jobs& jobs, float) { family_.follow(things, jobs); });
        // Every chair that has just come by in front says so. In the next step all lamps have heard it.
        systems_.add<const Tells, const Pose, const Before>("tell", [](Things& things, Jobs& jobs, float) {
            things.each<const Tells, const Pose, const Before>(jobs, [](Later& later, Thing, const Tells& tells, const Pose& pose, const Before& before) {
                if (pose.at.z > -2 && (pose.at.x > 0) != (before.pose.at.x > 0)) {
                    later.tell(Passed{tells.colour});
                }
            });
        });
        systems_.add<const Listens, Glow>("listen", [](Things& things, Jobs& jobs, float) {
            const std::span<const Passed> passed = things.told<Passed>();
            things.each<const Listens, Glow>(jobs, [&](const Listens& listens, Glow& glow) {
                glow.colour = passed.empty() ? glow.colour + (listens.own - glow.colour) * 0.015F : passed.back().colour;
            });
        });
    }
    ~SquareFromAText() override {
        painter_.place_shapes({});
        for (const ShapeHandle form : forms_) {
            painter_.forget_shape(form);
        }
        painter_.forget_shape(floor_), painter_.forget_textures(textures_), painter_.forget_textures(reliefs_);
    }
    SquareFromAText(const SquareFromAText&) = delete;
    SquareFromAText& operator=(const SquareFromAText&) = delete;

    std::optional<Daylight> daylight() const override {
        Daylight day = dusk(0.16F);
        day.glowing = 2;
        return day;
    }
    View view() const override { return {{-2.6, 3.4, 13.4}, {0.2, 2.1, -2}}; }

    void step() override {
        ++steps_;
        things_.next_step();
        passed_ += static_cast<int>(things_.told<Passed>().size());
        systems_.run(things_, jobs_, 1.0F / 60);
    }

    void draw(Picture& picture, double share) override {
        const auto part = static_cast<float>(share);
        for (std::vector<ShapeThing>& list : lists_) {
            list.clear();
        }
        things_.each<const Look, const Pose>([&](Thing thing, const Look& look, const Pose& pose) {
            const Before* const before = things_.get<const Before>(thing);
            const Glow* const glow = things_.get<const Glow>(thing);
            const Transform at = before != nullptr ? between(before->pose, pose, part) : pose;
            const Vec3 light = (glow != nullptr ? glow->colour : look.colour) * look.shines;
            lists_[static_cast<std::size_t>(look.form)].push_back({sized(placement(at, picture.camera.eye), look.size), {.red = look.colour.x, .green = look.colour.y, .blue = look.colour.z, .rough = look.rough, .shines = {light.x, light.y, light.z}, .metal = look.metal}});
            if (glow != nullptr) {
                picture.lamps.push_back({.at = at.at, .light = glow->colour * glow->bright, .reach = glow->reach, .shadows = true, .body = 0.24F});
            }
        });
        floor_thing_ = {placement(Transform{}, picture.camera.eye), {.red = 0.5F, .green = 0.48F, .blue = 0.45F, .rough = 0.75F}};
        groups_.assign(1, {.shape = floor_, .things = {&floor_thing_, 1}, .textures = textures_, .reliefs = reliefs_});
        for (std::size_t form = 0; form < kForms; ++form) {
            groups_.push_back({.shape = forms_[form], .things = lists_[form]});
        }
        painter_.place_shapes(groups_);
    }

    void knobs(Knobs& knobs) override {
        knobs.heading("The text says something else");
        if (knobs.press("tall lamps, slow chairs")) {
            renew("size=0.045,1.5,0.045 colour=0.05", "size=0.09,1.5,0.09 colour=0.05", "speed=0.9", "speed=0.3");
        }
        if (knobs.press("as it was")) {
            renew("", "", "", "");
        }
        knobs.heading("One of the things");
        float number = static_cast<float>(chosen_);
        if (knobs.slide("number", number, 0, static_cast<float>(all_.size() - 1))) {
            chosen_ = static_cast<std::size_t>(std::round(number));
        }
        show_thing(knobs, kinds_, things_, all_[chosen_]);
    }

    std::uint64_t state() const override {
        std::uint64_t all = mix(kNothingYet, passed_);
        things_.each<const Pose>([&](const Pose& pose) { all = mix(mix(mix(all, pose.at.x), pose.at.y), pose.at.z); });
        things_.each<const Glow>([&](const Glow& glow) { all = mix(mix(all, glow.colour.x), glow.colour.y); });
        return all;
    }
    std::string wrong() const override {
        // Four chairs at 0.9 radians a second: one comes by every 1.75 s.
        const int expected = static_cast<int>(static_cast<float>(steps_) / 60 * 0.9F * 4 / (2 * std::numbers::pi_v<float>));
        return std::abs(passed_ - expected) > 1 ? std::format("{} chairs have told that they passed, and {} should have", passed_, expected) : std::string{};
    }

private:
    static constexpr auto kForms = static_cast<std::size_t>(Form::kCount);

    static const Descriptions& describe(Descriptions& kinds) {
        kinds.add_engine_kinds();
        kinds.add<Look>("look", field("form", &Look::form).called({"ball", "box", "pole", "cone", "ring"}), field("size", &Look::size).within(0.001, 5), field("colour", &Look::colour).as_colour(), field("rough", &Look::rough).within(0, 1),
                        field("metal", &Look::metal).within(0, 1), field("shines", &Look::shines).within(0, 10));
        kinds.add<Glow>("glow", field("colour", &Glow::colour).as_colour(), field("bright", &Glow::bright).within(0, 10), field("reach", &Glow::reach).within(0.5, 20));
        kinds.add<Spins>("spins", field("speed", &Spins::speed).within(-3, 3));
        kinds.add<Tells>("tells", field("colour", &Tells::colour).as_colour());
        kinds.add<Listens>("listens", field("own", &Listens::own).as_colour());
        return kinds;
    }
    // Reads the text anew with two places in it changed, as if someone had saved the file, and all things follow.
    void renew(std::string_view one, std::string_view for_one, std::string_view two, std::string_view for_two) {
        std::string text(kText);
        for (const auto& [old, now] : {std::pair{one, for_one}, std::pair{two, for_two}}) {
            if (!old.empty()) {
                text.replace(text.find(old), old.size(), now);
            }
        }
        const Prefabs fresh(kinds_, text);
        fresh.renew(things_, prefabs_);
        prefabs_ = fresh;
    }

    Jobs& jobs_;
    Painter& painter_;
    Descriptions kinds_;
    Prefabs prefabs_;
    mutable Things things_;  // state() only reads, but a loop over things is never const
    Family family_;
    Systems systems_;
    std::vector<Thing> all_;
    std::size_t chosen_ = 0;
    TextureHandle textures_{}, reliefs_{};
    ShapeHandle floor_{};
    std::array<ShapeHandle, kForms> forms_{};
    std::array<std::vector<ShapeThing>, kForms> lists_;
    std::vector<ShapeGroup> groups_;
    ShapeThing floor_thing_;
    int passed_ = 0, steps_ = 0;
};

const SceneEntry kEntry{"Square from a text", "Lamps, benches and a chairoplane, all made as one text says. A chair that comes by in front tells it, and the lamps take on its colour. Tab: any one of the things with all its numbers, and what happens when the text changes.",
                        [](Host& host) { return std::make_unique<SquareFromAText>(host); }};

}  // namespace

}  // namespace lab
