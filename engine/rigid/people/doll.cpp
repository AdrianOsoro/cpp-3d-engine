#include "engine/rigid/people/doll.hpp"

#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace engine::rigid {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

// Puts a person together, bone by bone. All lengths are parts of the height and all weights parts of the whole weight.
class Builder {
public:
    Builder(float height, float kilos, float stiff) : height_(height), kilos_(kilos), stiff_(stiff * kilos / 75) {}

    int box(std::string_view name, float weighs, Vec3 middle, Vec3 half) { return bone(name, weighs, middle, {.shape = Shape::box, .half = half}); }
    // Straight down from `top`, as long as from joint to joint.
    int limb(std::string_view name, float weighs, Vec3 top, float length, float wide) { return bone(name, weighs, top - Vec3{0, length / 2, 0}, {.shape = Shape::capsule, .half = {wide, length / 2 - wide, 0}}); }

    // `holds`: newton metres of a grown person of 75 kg.
    void ball(int bone, int on, Vec3 at, Vec3 axis, Vec3 towards, float lean, float twist, float holds) {
        join(bone, on, at, {.kind = JointKind::ball, .axis = axis, .low = -twist, .high = twist, .lean = lean, .towards = towards}, holds);
    }
    void hinge(int bone, int on, Vec3 at, Vec3 axis, float low, float high, float holds) { join(bone, on, at, {.kind = JointKind::hinge, .axis = axis, .low = low, .high = high}, holds); }

    DollPlan done() { return std::move(plan_); }

private:
    int bone(std::string_view name, float weighs, Vec3 middle, Solid solid) {
        solid.half = solid.half * height_;
        plan_.bones.push_back({.name = std::string(name), .solid = solid, .middle = middle * height_, .density = weighs * kilos_ / volume(solid)});
        return static_cast<int>(plan_.bones.size()) - 1;
    }
    void join(int bone, int on, Vec3 at, JointSetup joint, float holds) {
        Bone& b = plan_.bones[static_cast<std::size_t>(bone)];
        b.on = on;
        b.joint = joint;
        b.joint.at = Place{} + at * height_;
        b.joint.motor.strength = holds * stiff_;
    }

    float height_, kilos_, stiff_;
    DollPlan plan_;
};

}  // namespace

// Lengths from Drillis and Contini, Body Segment Parameters (1966), and weights from Dempster, both as in Winter, Biomechanics and Motor Control of
// Human Movement. The angles are what healthy joints can do, rounded: an elbow bends by 150 degrees, a knee by 140, and neither goes back.
DollPlan person(float height, float kilos, float stiff) {
    constexpr float kAnkle = 0.039f, kKnee = 0.285f, kHip = 0.530f, kShoulder = 0.818f, kElbow = 0.632f, kWrist = 0.486f, kThumb = 0.05f;
    constexpr Vec3 kUp{0, 1, 0}, kDown{0, -1, 0}, kRight{1, 0, 0};
    Builder b(height, kilos, stiff);
    const int pelvis = b.box("pelvis", 0.142f, {0, 0.532f, 0}, {0.085f, 0.046f, 0.055f});
    const int belly = b.box("belly", 0.139f, {0, 0.625f, 0}, {0.074f, 0.042f, 0.05f});
    const int chest = b.box("chest", 0.216f, {0, 0.748f, 0}, {0.099f, 0.076f, 0.06f});
    const int head = b.limb("head", 0.081f, {0, 1, 0}, 0.142f, 0.052f);
    b.ball(belly, pelvis, {0, 0.58f, 0}, kUp, kUp, 0.45f, 0.35f, 14);
    b.ball(chest, belly, {0, 0.67f, 0}, kUp, kUp, 0.35f, 0.35f, 14);
    b.ball(head, chest, {0, 0.845f, 0}, kUp, kUp, 0.7f, 1.2f, 4);
    for (const float side : {-1.0f, 1.0f}) {
        const std::string which = side < 0 ? "left " : "right ";
        const float arm = 0.129f * side, leg = 0.052f * side;
        const int upper = b.limb(which + "upper arm", 0.028f, {arm, kShoulder, 0}, kShoulder - kElbow, 0.026f);
        const int lower = b.limb(which + "forearm", 0.016f, {arm, kElbow, 0}, kElbow - kWrist, 0.021f);
        const int hand = b.box(which + "hand", 0.006f, {arm, kWrist - kThumb, 0}, {0.011f, kThumb, 0.022f});
        b.ball(upper, chest, {arm, kShoulder, 0}, kDown, {0.6f * side, 0, -0.8f}, 1.75f, 1.3f, 5);  // forwards, to the side and up, hardly back
        b.hinge(lower, upper, {arm, kElbow, 0}, kRight, 0, 2.6f, 2.5f);
        b.ball(hand, lower, {arm, kWrist, 0}, kDown, kDown, 0.9f, 1.2f, 0.5f);  // here the forearm's own twist as well
        const int thigh = b.limb(which + "thigh", 0.1f, {leg, kHip, 0}, kHip - kKnee, 0.045f);
        const int shin = b.limb(which + "shin", 0.0465f, {leg, kKnee, 0}, kKnee - kAnkle, 0.032f);
        const int foot = b.box(which + "foot", 0.0145f, {leg, 0.02f, -0.042f}, {0.025f, 0.02f, 0.072f});
        b.ball(thigh, pelvis, {leg, kHip, 0}, kDown, {0.2f * side, -0.64f, -0.77f}, 1.25f, 0.6f, 14);  // 120 degrees forwards, 20 back
        b.hinge(shin, thigh, {leg, kKnee, 0}, kRight * -1, 0, 2.4f, 6);
        b.hinge(foot, shin, {leg, kAnkle, 0}, kRight, -0.85f, 0.35f, 2.5f);
    }
    return b.done();
}

Doll add(World& world, const DollPlan& plan, const Transform& where, Vec3 velocity) {
    for (std::size_t i = 0; i < plan.bones.size(); ++i) {
        if (plan.bones[i].on >= static_cast<int>(i)) {
            throw std::invalid_argument("the bone `" + plan.bones[i].name + "` hangs on one that does not come before it");
        }
    }
    Doll doll;
    for (const Bone& bone : plan.bones) {
        Setup s;
        s.solid = bone.solid, s.density = bone.density, s.velocity = velocity;
        s.where = {where.at + turned(where.turn, bone.middle), where.turn * bone.turn};
        doll.bones.push_back(world.add(s));
        if (bone.on < 0) {
            doll.joints.emplace_back();
            continue;
        }
        JointSetup j = bone.joint;
        j.a = doll.bones[static_cast<std::size_t>(bone.on)], j.b = doll.bones.back();
        j.at = where.at + turned(where.turn, j.at - Place{});
        j.axis = turned(where.turn, j.axis), j.towards = turned(where.turn, j.towards);
        doll.joints.push_back(world.connect(j));
    }
    return doll;
}

void remove(World& world, const Doll& doll) {
    for (const BodyId bone : doll.bones) {
        if (world.alive(bone)) {
            world.remove(bone);
        }
    }
}

}  // namespace engine::rigid
