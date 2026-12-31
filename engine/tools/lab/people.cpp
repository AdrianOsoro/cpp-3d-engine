#include "engine/tools/lab/people.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <string>

#include "engine/animation/blend.hpp"
#include "engine/animation/pace.hpp"
#include "engine/base/must.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kStep = 1.0F / 60;

const Clip& clip_of(const ShapeModel& model, std::string_view name) {
    const auto found = std::ranges::find(model.clips, name, &Clip::name);
    ENGINE_MUST(found != model.clips.end());
    return *found;
}

Role make_role(const ShapeModel& model, std::span<const std::uint32_t> soles) {
    const auto clip = [&](std::string_view name) { return &clip_of(model, name); };
    const float walks = pace_of(model.skeleton, *clip("walk"), soles), runs = pace_of(model.skeleton, *clip("run"), soles);
    Role role{.skeleton = &model.skeleton, .inputs = {"speed", "leaps", "lands", "greets"}, .layers = {}};
    enum : std::uint32_t { goes, flies, bends };
    const Asked in_a_hurry{.input = 0, .is = Is::above, .value = 1};
    role.layers.push_back({.states = {{.name = "goes", .clips = {{clip("idle"), 0}, {clip("walk"), walks}, {clip("run"), runs}}, .input = 0, .paced = true},
                                      {.name = "flies", .clips = {{clip("jump")}}, .loops = false},
                                      {.name = "bends", .clips = {{clip("land")}}, .loops = false}},
                           .transitions = {{.from = goes, .to = flies, .seconds = 0.12F, .when = {{.input = 1, .is = Is::told}}},
                                    {.from = bends, .to = flies, .seconds = 0.12F, .when = {{.input = 1, .is = Is::told}}},
                                    {.from = flies, .to = goes, .seconds = 0.16F, .when = {{.input = 2, .is = Is::told}, in_a_hurry}},
                                    {.from = flies, .to = bends, .seconds = 0.07F, .when = {{.input = 2, .is = Is::told}}},
                                    {.from = bends, .to = goes, .seconds = 0.2F, .when = {in_a_hurry}},
                                    {.from = bends, .to = goes, .seconds = 0.15F, .when = {{.input = 0, .is = Is::over}}}},
                           .mask = {}});
    // The right arm greets, and the rest goes on with what it does.
    role.layers.push_back({.states = {{.name = "nothing", .clips = {}}, {.name = "waves", .clips = {{clip("wave")}}}},
                           .transitions = {{.from = 0, .to = 1, .seconds = 0.35F, .when = {{.input = 3, .is = Is::above, .value = 0.5F}}},
                                    {.from = 1, .to = 0, .seconds = 0.45F, .when = {{.input = 3, .is = Is::below, .value = 0.5F}}}},
                           .mask = mask_from(model.skeleton, model.skeleton.bone("right shoulder"), 2)});
    must_fit(role);
    return role;
}

float turn_to(Vec3 ahead) { return std::atan2(ahead.x, -ahead.z); }
// From a to b the shorter way round.
float round_to(float a, float b) { return std::remainder(b - a, 2 * std::numbers::pi_v<float>); }

}  // namespace

People::Figure::Figure(Painter& painter, const std::string& path) : model(load_shape_model(path)), shown(painter, model), hips(model.skeleton.bone("hips")) {
    std::array<std::uint32_t, 4> soles{};
    for (std::size_t i = 0; i < 2; ++i) {
        const std::string side = i == 0 ? "left " : "right ";
        legs[i] = {model.skeleton.bone(side + "thigh"), model.skeleton.bone(side + "shin"), model.skeleton.bone(side + "foot")};
        toes[i] = model.skeleton.bone(side + "toes");
        soles[i] = legs[i].end, soles[2 + i] = toes[i];
    }
    role = make_role(model, soles);
}

People::People(Painter& painter) {
    std::vector<std::string> paths;
    for (const auto& file : std::filesystem::directory_iterator(LAB_PEOPLE)) {
        paths.push_back(file.path().string());
    }
    std::ranges::sort(paths);  // a folder is in no order
    for (const std::string& path : paths) {
        figures_.push_back(std::make_unique<Figure>(painter, path));
    }
    ENGINE_MUST(!figures_.empty());
}

std::size_t People::add(Place feet, Vec3 ahead) {
    const std::size_t i = people_.size();
    const Figure& figure = *figures_[i % figures_.size()];
    const std::size_t bones = figure.model.skeleton.bones.size();
    people_.push_back({.figure = &figure, .walker = rigid::Walker(feet), .acting = Acting(figure.role, static_cast<std::uint32_t>(i)), .feet = Feet(figure.model.skeleton, figure.hips, figure.legs), .at = feet, .was = feet, .turn = turn_to(ahead), .turned_from = turn_to(ahead),
                       .now = std::vector<Placement>(bones), .before = std::vector<Placement>(bones)});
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
    const Skeleton& skeleton = p.figure->model.skeleton;
    stance_.assign(p.acting.stance().begin(), p.acting.stance().end()), stood_.resize(stance_.size());
    stand(skeleton, stance_, stood_);
    put_feet(p, world, kStep);
    watch_soles(p, even_pace && p.fast > 0.5F && p.fast < 1.6F, kStep);
    skin(skeleton, stood_, p.now);
}

// Looks for the ground under each foot, from knee height down.
void People::put_feet(Person& p, const rigid::World& world, float seconds) {
    constexpr float kFrom = 0.55F, kDown = 1.1F;
    const Quat turn = looking(p.turn, 0);
    std::array<Feet::Ground, 2> grounds{};
    for (std::size_t i = 0; i < 2; ++i) {
        const Vec3 foot = turned(turn, stood_[p.figure->legs[i].end].at);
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
        const Vec3 now = turned(turn, stood_[i < 2 ? p.figure->legs[i].end : p.figure->toes[i - 2]].at);
        const Vec3 went = (now - p.soles[i]) + (p.at - p.was);
        least = std::min(least, std::hypot(went.x, went.z) / seconds);
        p.soles[i] = now;
    }
    if (even_pace && std::abs(p.turn - p.turned_from) < 1e-3F) {
        slid_ += static_cast<double>(least), ++looked_;
    }
}

void People::show(const Picture& picture, float share, std::vector<ShapeGroup>& out, std::uint64_t who) {
    for (const auto& figure : figures_) {
        figure->places.clear(), figure->bones.clear(), figure->who.clear();
    }
    for (std::size_t i = 0; i < people_.size(); ++i) {
        const Person& p = people_[i];
        Figure& figure = *figures_[i % figures_.size()];
        figure.places.push_back(placement({p.was + (p.at - p.was) * share, looking(p.turned_from + (p.turn - p.turned_from) * share, 0)}, picture.camera.eye));
        figure.who.push_back(who++);
        for (std::size_t bone = 0; bone < p.now.size(); ++bone) {  // so near to each other that a straight line will do
            Placement& between = figure.bones.emplace_back();
            for (std::size_t k = 0; k < between.m.size(); ++k) {
                between.m[k] = p.before[bone].m[k] + (p.now[bone].m[k] - p.before[bone].m[k]) * share;
            }
        }
    }
    for (const auto& figure : figures_) {
        if (!figure->places.empty()) {
            figure->shown.show(figure->places, out, figure->who, figure->bones);
        }
    }
}

std::uint64_t People::state(std::uint64_t so_far) const {
    for (const Person& p : people_) {
        so_far = mix(mix(mix(mix(so_far, p.at.x), p.at.y), p.at.z), p.turn);
    }
    return so_far;
}

}  // namespace lab
