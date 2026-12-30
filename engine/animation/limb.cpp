#include "engine/animation/limb.hpp"

#include <algorithm>
#include <cmath>

#include "engine/base/must.hpp"

namespace engine {

void reach(const Skeleton& skeleton, Limb limb, Vec3 goal, Vec3 bends, float share, std::span<BonePose> stance, std::span<BonePose> stood) {
    ENGINE_MUST(limb.end < stance.size() && stance.size() == stood.size() && skeleton.bones[limb.lower].parent == limb.upper && skeleton.bones[limb.end].parent == limb.lower);
    const Vec3 hip = stood[limb.upper].at, knee = stood[limb.lower].at, foot = stood[limb.end].at;
    goal = foot + (goal - foot) * std::clamp(share, 0.0F, 1.0F);
    const float upper = length(knee - hip), lower = length(foot - knee), wanted = length(goal - hip);
    if (share <= 0 || !(upper > 1e-6F) || !(lower > 1e-6F) || !(wanted > 1e-6F)) {
        return;
    }
    const Vec3 along = (goal - hip) * (1 / wanted);
    // Never quite straight: there the knee would jump from one side to the other.
    const float far = std::clamp(wanted, std::abs(upper - lower) + (upper + lower) * 1e-4F, (upper + lower) * 0.9999F);
    const float on_line = (upper * upper - lower * lower + far * far) / (2 * far), aside = std::sqrt(std::max(upper * upper - on_line * on_line, 0.0F));
    const auto across = [&](Vec3 way) { return way - along * dot(way, along); };
    Vec3 side = across(bends);
    if (dot(side, side) < 1e-8F * dot(bends, bends) || dot(bends, bends) < 1e-12F) {
        side = across(knee - hip);  // whoever points along the limb says nothing: it bends as it did
    }
    if (dot(side, side) < 1e-12F) {
        side = across(std::abs(along.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0});
    }
    const Vec3 new_knee = hip + along * on_line + unit(side) * aside, new_foot = hip + along * far;

    const Quat first = turn_from_to(knee - hip, new_knee - hip);
    const Quat second = turn_from_to(turned(first, foot - knee), new_foot - new_knee);
    const Quat thigh = evened(first * stood[limb.upper].turn), shin = evened(second * first * stood[limb.lower].turn), as_before = stood[limb.end].turn;
    const std::uint32_t above = skeleton.bones[limb.upper].parent;
    stance[limb.upper].turn = above == kNoBone ? thigh : evened(back(stood[above].turn) * thigh);
    stance[limb.lower].turn = evened(back(thigh) * shin);
    stance[limb.end].turn = evened(back(shin) * as_before);
    stand(skeleton, stance, stood, limb.upper);
}

Feet::Feet(const Skeleton& skeleton, std::uint32_t hips, std::span<const Limb> legs) : skeleton_(&skeleton), hips_(hips) {
    std::vector<BonePose> stood = skeleton.rest();
    stand(skeleton, stood, stood);
    ENGINE_MUST(hips < stood.size());
    for (const Limb& leg : legs) {
        ENGINE_MUST(leg.end < stood.size());
        feet_.push_back({.leg = leg, .sole = stood[leg.end].at.y});
    }
}

void Feet::stand_on(std::span<const Ground> grounds, float share, float seconds, std::span<BonePose> stance, std::span<BonePose> stood) {
    ENGINE_MUST(grounds.size() == feet_.size());
    constexpr float kFast = 14, kHipsFast = 9;  // by 1/e in 1/kFast seconds. The hips are heavy
    const float goes = 1 - std::exp(-kFast * seconds), hips_go = 1 - std::exp(-kHipsFast * seconds);
    share_ += (std::clamp(share, 0.0F, 1.0F) - share_) * goes;
    float lowest = grounds.empty() ? 0.0F : kFarthest;
    for (std::size_t i = 0; i < feet_.size(); ++i) {
        Foot& foot = feet_[i];
        const bool there = std::abs(grounds[i].high) <= kFarthest;
        foot.high += ((there ? grounds[i].high : 0) - foot.high) * goes;
        foot.side = unit(foot.side + ((there ? grounds[i].side : Vec3{0, 1, 0}) - foot.side) * goes);
        lowest = std::min(lowest, foot.high);
    }
    lower_ += (std::min(lowest, 0.0F) - lower_) * hips_go;  // never up: the knees do that
    if (share_ < 1e-3F) {
        return;
    }
    const std::uint32_t above = skeleton_->bones[hips_].parent;
    const Vec3 at = stood[hips_].at + Vec3{0, lower_ * share_, 0};
    for (Foot& foot : feet_) {
        foot.goal = stood[foot.leg.end].at + Vec3{0, foot.high, 0};
    }
    stance[hips_].at = above == kNoBone ? at : inverse(stood[above]).put(at);
    stand(*skeleton_, stance, stood, hips_);
    for (const Foot& foot : feet_) {
        const std::uint32_t end = foot.leg.end, shin = foot.leg.lower;
        reach(*skeleton_, foot.leg, foot.goal, {0, 0, -1}, share_, stance, stood);
        // The higher it is lifted in the step, the less it cares how the ground lies.
        const float lifted = std::clamp((stood[end].at.y - foot.high - foot.sole) / 0.15F, 0.0F, 1.0F);
        const Quat lies = mixed(Quat{}, turn_from_to({0, 1, 0}, foot.side), share_ * (1 - lifted));
        stance[end].turn = evened(back(stood[shin].turn) * lies * stood[end].turn);
        stand(*skeleton_, stance, stood, end);
    }
}

}  // namespace engine
