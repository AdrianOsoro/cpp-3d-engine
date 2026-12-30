#include "engine/tools/lab/people.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "engine/animation/blend.hpp"
#include "engine/base/must.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kStep = 1.0F / 60;
constexpr float kWalk = 1.291F, kRun = 3.388F;  // metres a second: at which the feet of these movements do not slide, as make_person.py has told

const Clip& clip_of(const ShapeModel& model, std::string_view name) {
    const auto found = std::ranges::find(model.clips, name, &Clip::name);
    ENGINE_MUST(found != model.clips.end());
    return *found;
}

Role make_role(const ShapeModel& model) {
    const auto clip = [&](std::string_view name) { return &clip_of(model, name); };
    Role role{.skeleton = &model.skeleton, .inputs = {"speed", "leaps", "lands", "greets"}, .layers = {}};
    enum : std::uint32_t { goes, flies, bends };
    const Asked in_a_hurry{.input = 0, .is = Is::above, .value = 1};
    role.layers.push_back({.states = {{.name = "goes", .clips = {{clip("idle"), 0}, {clip("walk"), kWalk}, {clip("run"), kRun}}, .input = 0, .paced = true},
                                      {.name = "flies", .clips = {{clip("jump")}}, .loops = false},
                                      {.name = "bends", .clips = {{clip("land")}}, .loops = false}},
                           .ways = {{.from = goes, .to = flies, .seconds = 0.12F, .when = {{.input = 1, .is = Is::told}}},
                                    {.from = bends, .to = flies, .seconds = 0.12F, .when = {{.input = 1, .is = Is::told}}},
                                    {.from = flies, .to = goes, .seconds = 0.16F, .when = {{.input = 2, .is = Is::told}, in_a_hurry}},
                                    {.from = flies, .to = bends, .seconds = 0.07F, .when = {{.input = 2, .is = Is::told}}},
                                    {.from = bends, .to = goes, .seconds = 0.2F, .when = {in_a_hurry}},
                                    {.from = bends, .to = goes, .seconds = 0.15F, .when = {{.input = 0, .is = Is::over}}}},
                           .mask = {}});
    // The right arm greets, and the rest goes on with what it does.
    role.layers.push_back({.states = {{.name = "nothing", .clips = {}}, {.name = "waves", .clips = {{clip("wave")}}}},
                           .ways = {{.from = 0, .to = 1, .seconds = 0.35F, .when = {{.input = 3, .is = Is::above, .value = 0.5F}}},
                                    {.from = 1, .to = 0, .seconds = 0.45F, .when = {{.input = 3, .is = Is::below, .value = 0.5F}}}},
                           .mask = mask_from(model.skeleton, model.skeleton.bone("right shoulder"), 2)});
    must_fit(role);
    return role;
}

float turn_to(Vec3 ahead) { return std::atan2(ahead.x, -ahead.z); }
// From a to b the shorter way round.
float round_to(float a, float b) { return std::remainder(b - a, 2 * std::numbers::pi_v<float>); }

constexpr Surface cloth(float red, float green, float blue, float rough) { return {.red = red, .green = green, .blue = blue, .rough = rough}; }

}  // namespace

People::People(Painter& painter) : model_(load_shape_model(LAB_PERSON)), shown_(painter, model_), role_(make_role(model_)), hips_(model_.skeleton.bone("hips")) {
    for (std::size_t i = 0; i < 2; ++i) {
        const std::string side = i == 0 ? "left " : "right ";
        legs_[i] = {model_.skeleton.bone(side + "thigh"), model_.skeleton.bone(side + "shin"), model_.skeleton.bone(side + "foot")};
        toes_[i] = model_.skeleton.bone(side + "toes");
    }
    stance_.resize(model_.skeleton.bones.size()), stood_.resize(stance_.size());
}

std::size_t People::add(Place feet, Vec3 ahead) {
    constexpr std::array kShirts{cloth(0.55F, 0.04F, 0.03F, 0.85F), cloth(0.05F, 0.17F, 0.40F, 0.85F), cloth(0.62F, 0.40F, 0.05F, 0.8F), cloth(0.55F, 0.53F, 0.48F, 0.9F), cloth(0.03F, 0.20F, 0.13F, 0.85F), cloth(0.26F, 0.07F, 0.20F, 0.8F), cloth(0.05F, 0.05F, 0.06F, 0.8F)};
    constexpr std::array kTrousers{cloth(0.045F, 0.06F, 0.11F, 0.85F), cloth(0.05F, 0.047F, 0.045F, 0.8F), cloth(0.30F, 0.23F, 0.14F, 0.9F), cloth(0.12F, 0.125F, 0.13F, 0.85F), cloth(0.02F, 0.035F, 0.075F, 0.8F)};
    constexpr std::array kSkins{cloth(0.46F, 0.24F, 0.15F, 0.5F), cloth(0.09F, 0.042F, 0.024F, 0.42F), cloth(0.60F, 0.36F, 0.26F, 0.5F), cloth(0.22F, 0.105F, 0.055F, 0.45F)};
    constexpr std::array kHairs{cloth(0.012F, 0.009F, 0.008F, 0.5F), cloth(0.025F, 0.016F, 0.01F, 0.55F), cloth(0.16F, 0.085F, 0.03F, 0.6F), cloth(0.007F, 0.006F, 0.006F, 0.55F), cloth(0.07F, 0.03F, 0.014F, 0.55F)};
    const std::size_t i = people_.size();
    people_.push_back({.walker = rigid::Walker(feet), .acting = Acting(role_, static_cast<std::uint32_t>(i)), .feet = Feet(model_.skeleton, hips_, legs_), .at = feet, .was = feet, .turn = turn_to(ahead), .turned_from = turn_to(ahead),
                       .now = std::vector<Placement>(stance_.size()), .before = std::vector<Placement>(stance_.size())});
    dressed_[0].push_back(kShirts[i % kShirts.size()]), dressed_[1].push_back(kTrousers[i * 3 % kTrousers.size()]);
    dressed_[2].push_back(kSkins[i * 3 % kSkins.size()]), dressed_[3].push_back(kHairs[i * 3 % kSkins.size() == 1 ? 0 : i * 2 % kHairs.size()]);
    return i;
}

void People::step(std::size_t i, rigid::World& world, const rigid::WalkerWish& wish, Vec3 looks, bool waves) {
    Person& p = people_[i];
    p.was = p.at, p.turned_from = p.turn, p.before = p.now;
    p.walker.step(world, wish, kStep);
    p.at = p.walker.feet();
    const Vec3 going{p.walker.velocity().x, 0, p.walker.velocity().z};
    const float fast = length(going);
    const bool even_pace = std::abs(fast - p.fast) < 0.02F && p.walker.on_ground();
    p.fast += (fast - p.fast) * 0.2F;
    const Vec3 ahead = fast > 0.2F ? going : Vec3{looks.x, 0, looks.z};
    if (dot(ahead, ahead) > 0) {
        p.turn += round_to(p.turn, turn_to(ahead)) * 0.14F;
    }

    const bool in_air = !p.walker.on_ground();
    if (in_air && !p.in_air && (wish.jump > 0 || p.walker.velocity().y < -1.5F)) {  // and not at every step of a stair
        p.acting.tell(leaps), p.in_air = true;
    } else if (!in_air && p.in_air) {
        p.acting.tell(lands), p.in_air = false;
    }
    p.acting.set(speed, p.fast), p.acting.set(greets, waves ? 1.0F : 0.0F);
    heard_.clear();
    p.acting.step(kStep, heard_, every_so_many(length(p.at - eye_), 25));
    std::ranges::copy(p.acting.stance(), stance_.begin());
    stand(model_.skeleton, stance_, stood_);
    put_feet(p, world, kStep);
    watch_soles(p, even_pace && p.fast > 0.5F && p.fast < 1.6F, kStep);
    skin(model_.skeleton, stood_, p.now);
}

// Looks for the ground under each foot, from knee height down.
void People::put_feet(Person& p, const rigid::World& world, float seconds) {
    constexpr float kFrom = 0.55F, kDown = 1.1F;
    const Quat turn = looking(p.turn, 0);
    std::array<Feet::Ground, 2> grounds{};
    for (std::size_t i = 0; i < 2; ++i) {
        const Vec3 foot = turned(turn, stood_[legs_[i].end].at);
        const auto met = world.first_on(p.at + Vec3{foot.x, kFrom, foot.z}, {0, -kDown, 0});
        grounds[i] = met ? Feet::Ground{(met->at - p.at).y, turned(back(turn), met->out)} : Feet::Ground{-1, {0, 1, 0}};
    }
    p.feet.stand_on(grounds, p.in_air ? 0.0F : 1.0F, seconds, stance_, stood_);
}

// While somebody walks, one point of one foot should stand still: the ankle, or the ball of the foot once they roll over it.
void People::watch_soles(Person& p, bool even_pace, float seconds) {
    const Quat turn = looking(p.turn, 0);
    float least = 1e9F;
    for (std::size_t i = 0; i < p.soles.size(); ++i) {
        const Vec3 now = turned(turn, stood_[i < 2 ? legs_[i].end : toes_[i - 2]].at);
        const Vec3 went = (now - p.soles[i]) + (p.at - p.was);
        least = std::min(least, std::hypot(went.x, went.z) / seconds);
        p.soles[i] = now;
    }
    if (even_pace && std::abs(p.turn - p.turned_from) < 1e-3F) {
        slid_ += static_cast<double>(least), ++looked_;
    }
}

void People::show(const Picture& picture, float share, std::vector<ShapeGroup>& out, std::uint64_t who) {
    places_.clear(), bones_.clear(), who_.clear();
    for (const Person& p : people_) {
        places_.push_back(placement({p.was + (p.at - p.was) * share, looking(p.turned_from + (p.turn - p.turned_from) * share, 0)}, picture.camera.eye));
        who_.push_back(who++);
        for (std::size_t bone = 0; bone < p.now.size(); ++bone) {  // so near to each other that a straight line will do
            Placement& between = bones_.emplace_back();
            for (std::size_t k = 0; k < between.m.size(); ++k) {
                between.m[k] = p.before[bone].m[k] + (p.now[bone].m[k] - p.before[bone].m[k]) * share;
            }
        }
    }
    shown_.show(places_, out, who_, bones_);
    constexpr std::array<std::string_view, 4> kWhat{"shirt", "trousers", "skin", "hair"};
    for (std::size_t i = 0; i < kWhat.size(); ++i) {
        shown_.dress(kWhat[i], dressed_[i]);
    }
}

std::uint64_t People::state(std::uint64_t so_far) const {
    for (const Person& p : people_) {
        so_far = mix(mix(mix(mix(so_far, p.at.x), p.at.y), p.at.z), p.turn);
    }
    return so_far;
}

}  // namespace lab
