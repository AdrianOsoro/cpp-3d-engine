#include "engine/tools/lab/person.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace lab {

using namespace engine;

namespace {

constexpr float kBone = 0.21F, kThick = 0.062F;  // of arms and legs: half the length of each half, and the radius
constexpr float kWalkTurns = 4.2F, kClimbTurns = 5, kSwimTurns = 3.4F;  // radians for each metre
constexpr Colour kTrousers{52, 60, 82}, kSkin{226, 176, 140}, kShoes{60, 50, 46}, kHair{70, 48, 36};

Quat up_to(Vec3 way) {  // turns what points up so that it points there
    const Vec3 axis = cross({0, 1, 0}, way);
    const float across = length(axis);
    return across < 1e-5F ? turn_about({1, 0, 0}, way.y > 0 ? 0 : 3.14159265F) : turn_about(axis * (1 / across), std::atan2(across, way.y));
}

class Drawer {
public:
    Drawer(Bodies& bodies, Picture& picture, Transform at, std::uint64_t who) : bodies_(bodies), picture_(picture), at_(at), who_(who) {}

    // Between two points, as a capsule. Points are the person's own: x to the left, y up, z ahead.
    void part(Vec3 from, Vec3 to, float radius, float half_long, Colour colour) {
        const Vec3 way = to - from;
        const Transform own{Place{} + (from + to) * 0.5F, up_to(unit(way))};
        put({.shape = rigid::Shape::capsule, .half = {radius, half_long, 0}}, own, colour);
    }
    void box(Vec3 middle, Vec3 half, Colour colour) { put({.half = half}, {Place{} + middle, {}}, colour); }
    // Both halves of an arm or a leg. The joint between them lies on the line that halves the way, on the side of `bends`.
    void limb(Vec3 from, Vec3 to, Vec3 bends, Colour upper, Colour lower, Colour end) {
        const Vec3 all = to - from;
        const float far = std::clamp(length(all), 0.1F, 4 * kBone - 0.002F);
        const Vec3 way = unit(all), side = unit(bends - way * dot(bends, way)), last = from + way * far;
        const Vec3 joint = from + way * (far / 2) + side * std::sqrt(4 * kBone * kBone - far * far / 4);
        part(from, joint, kThick * 1.15F, kBone, upper), part(joint, last, kThick, kBone, lower);
        part(last, last + Vec3{0, 0, 0.09F}, kThick * 1.05F, 0.05F, end);
    }

private:
    void put(const rigid::Solid& solid, const Transform& own, Colour colour) {
        bodies_.draw(picture_, solid, {at_.at + turned(at_.turn, own.at - Place{}), at_.turn * own.turn}, colour, false, who_++);
    }
    Bodies& bodies_;
    Picture& picture_;
    Transform at_;
    std::uint64_t who_;
};

struct Pose {  // of hands and feet: the left one first
    std::array<Vec3, 2> hands, feet;
    float hips = 0.93F, chest = 1.38F, leans = 0;  // metres high; and how far the chest is before the hips
};

Pose pose_of(const Person& p) {
    Pose pose;
    const float low = std::clamp((1.8F - p.height) / 0.7F, 0.0F, 1.0F);
    for (std::size_t i = 0; i < 2; ++i) {
        const float side = i == 0 ? 1.0F : -1.0F, wide = std::min(p.fast * 0.22F, 0.36F);
        if (p.gait == Gait::climbs) {
            const float up = std::sin(p.gone * kClimbTurns) * side;
            pose.hands[i] = {side * 0.2F, 1.62F + 0.2F * up, 0.32F}, pose.feet[i] = {side * 0.13F, 0.22F - 0.18F * up, 0.24F};
        } else if (p.gait == Gait::swims) {
            const float turn = p.gone * kSwimTurns * 1.6F + (i == 0 ? 0 : 3.14159265F);
            pose.hands[i] = {side * 0.26F, 1.5F + 0.52F * std::cos(turn), 0.1F + 0.3F * std::sin(turn)};
            pose.feet[i] = {side * 0.1F, 0.08F, 0.16F * std::sin(p.gone * 14) * side};
        } else {
            const float turn = p.gone * kWalkTurns + (i == 0 ? 0 : 3.14159265F), air = p.gait == Gait::falls ? 1.0F : 0.0F;
            pose.feet[i] = {side * 0.1F, 0.06F + std::max(0.0F, std::cos(turn)) * wide * 0.4F + air * 0.12F, std::sin(turn) * wide + low * 0.05F};
            pose.hands[i] = {side * (0.3F + 0.2F * air), 0.76F - 0.22F * low + 0.4F * air, 0.08F - std::sin(turn) * wide * 0.8F + 0.25F * low};
        }
    }
    pose.hips -= p.gait == Gait::walks ? std::min(p.fast * 0.045F, 0.075F) : 0;  // wide steps let them down
    pose.hips -= 0.42F * low, pose.chest -= 0.62F * low, pose.leans = 0.34F * low;
    return pose;
}

}  // namespace

void draw(Bodies& bodies, Picture& picture, const Person& p, std::uint64_t who) {
    Transform at{p.feet, turn_about({0, 1, 0}, std::atan2(p.ahead.x, p.ahead.z))};
    if (p.gait == Gait::swims) {  // lies in the water with the head out of it, and the more so the faster it goes
        const float lies = std::min(p.fast, 1.0F) * 1.42F;
        const Quat turn = at.turn * turn_about({1, 0, 0}, lies);
        const Vec3 neck{0, 1.5F, 0};
        at = {p.feet + (neck - turned(turn, neck)) + p.ahead * (0.3F * lies) + Vec3{0, -0.05F * lies, 0}, turn};
    }
    const Pose pose = pose_of(p);
    const Vec3 hips{0, pose.hips, -pose.leans * 0.4F}, chest{0, pose.chest, pose.leans * 0.6F}, head = chest + Vec3{0, 0.27F, 0.03F + pose.leans * 0.2F};
    Drawer drawer(bodies, picture, at, who);
    drawer.part(hips + Vec3{0, 0.1F, 0}, chest - Vec3{0, 0.08F, 0}, 0.15F, 0.15F, p.shirt);
    drawer.part(chest - Vec3{0.1F, 0, 0}, chest + Vec3{0.1F, 0, 0}, 0.1F, 0.1F, p.shirt);
    drawer.part(hips - Vec3{0.05F, 0, 0}, hips + Vec3{0.05F, 0, 0}, 0.13F, 0.05F, kTrousers);
    drawer.part(head - Vec3{0, 0.03F, 0}, head + Vec3{0, 0.03F, 0}, 0.115F, 0.03F, kSkin);
    drawer.part(head + Vec3{0, 0.045F, -0.035F}, head + Vec3{0, 0.055F, -0.02F}, 0.118F, 0.005F, kHair);
    for (std::size_t i = 0; i < 2; ++i) {
        const float side = i == 0 ? 1.0F : -1.0F;
        drawer.limb(hips + Vec3{side * 0.09F, -0.03F, 0}, pose.feet[i], {0, 0, 1}, kTrousers, kTrousers, kShoes);
        drawer.limb(chest + Vec3{side * 0.22F, 0.02F, 0}, pose.hands[i], {side * 0.5F, -0.3F, -1}, p.shirt, kSkin, kSkin);
    }
}

}  // namespace lab
