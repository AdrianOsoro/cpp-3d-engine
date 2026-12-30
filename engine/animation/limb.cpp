#include "engine/animation/limb.hpp"

#include <algorithm>
#include <cmath>

#include "engine/base/must.hpp"

namespace engine {

namespace {

// The shortest turn that takes the direction of a to that of b.
Quat turn_from_to(Vec3 a, Vec3 b) {
    const float both = std::sqrt(dot(a, a) * dot(b, b)), along = dot(a, b);
    if (!(both > 1e-12F)) {
        return {};
    }
    if (along < both * -0.99999F) {  // right round: about any axis across
        const Vec3 other = std::abs(a.x) < std::abs(a.y) ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        return turn_about(unit(cross(a, other)), 3.14159265F);
    }
    const Vec3 axis = cross(a, b);
    return evened({axis.x, axis.y, axis.z, both + along});
}

}  // namespace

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

}  // namespace engine
