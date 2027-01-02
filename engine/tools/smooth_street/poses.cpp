#include "engine/tools/smooth_street/poses.hpp"

#include <algorithm>
#include <cmath>

namespace street {

namespace {

using engine::BonePose;
using engine::Vec3;

// 0 most of the time, and softly 1 for a while: `every` seconds again, for that share of it.
float now_and_then(double seconds, double every, float share, float of_own) {
    const auto at = static_cast<float>(std::fmod(seconds / every + static_cast<double>(of_own), 1.0));
    const float up = std::clamp((share - at) / (share * 0.3F), 0.0F, 1.0F) * std::clamp(at / (share * 0.3F), 0.0F, 1.0F);
    return up * up * (3 - 2 * up);
}

}  // namespace

Poser::Poser(const engine::Skeleton& skeleton) : skeleton_(skeleton), head_(skeleton.bone("head")), spine_(skeleton.bone("spine")), hangs_(skeleton.rest()) {
    std::vector<BonePose> stood(hangs_.size());
    stand(skeleton, hangs_, stood);
    const auto arm = [&](const char* upper, const char* lower, const char* end) {
        const Arm out{.limb = {skeleton.bone(upper), skeleton.bone(lower), skeleton.bone(end)}, .side = 1};
        return Arm{.limb = out.limb, .side = stood[out.limb.end].at.x > 0 ? 1.0F : -1.0F};
    };
    right_ = arm("right arm", "right forearm", "right hand"), left_ = arm("left arm", "left forearm", "left hand");
    for (const Arm& one : {right_, left_}) {
        reach(skeleton, one.limb, stood[one.limb.upper].at + Vec3{one.side * 0.10F, -0.9F, -0.06F}, {one.side * 0.3F, 0, 1}, 1, hangs_, stood);
    }
}

void Poser::hold(const Arm& arm, Vec3 from_shoulder, Vec3 elbow, float twist, std::span<BonePose> stance, std::span<BonePose> stood) const {
    const engine::Quat in_forearm = stance[arm.limb.end].turn;  // the wrist stays as straight as it was
    const Vec3 shoulder = stood[arm.limb.upper].at;
    reach(skeleton_, arm.limb, shoulder + Vec3{from_shoulder.x * arm.side, from_shoulder.y, from_shoulder.z}, {elbow.x * arm.side, elbow.y, elbow.z}, 1, stance, stood);
    const BonePose& forearm = stood[arm.limb.lower];
    BonePose& hand = stood[arm.limb.end];
    const engine::Quat turned = engine::turn_about(engine::unit(hand.at - forearm.at), twist * arm.side);
    hand.turn = turned * forearm.turn * in_forearm;
}

void Poser::turn_head(float right, float up, std::span<BonePose> stood) const { stood[head_].turn = engine::looking(right, up) * stood[head_].turn; }

void Poser::walk_as(float swing, float lean, std::span<BonePose> stance) const {
    for (const Arm& arm : {right_, left_}) {
        for (const std::uint32_t bone : {arm.limb.upper, arm.limb.lower}) {
            stance[bone] = mixed(hangs_[bone], stance[bone], swing);
        }
    }
    stance[spine_].turn = engine::turn_about({1, 0, 0}, -lean) * stance[spine_].turn;
}

void Poser::lay(Doing what, double seconds, float of_own, std::span<BonePose> stance, std::span<BonePose> stood) const {
    const auto slow = [&](double a_second, float from) { return static_cast<float>(std::sin(6.2832 * (seconds * a_second + static_cast<double>(of_own + from)))); };
    switch (what) {
    case Doing::nothing: break;
    case Doing::carries: break;  // walk_as() did it
    case Doing::talks: {
        const float speaks = 0.4F + 0.6F * now_and_then(seconds, 7, 0.7F, of_own), beat = slow(0.9, 0) * 0.05F + slow(1.7, 0.3F) * 0.03F;
        hold(of_own < 0.5F ? right_ : left_, {0.06F + 0.05F * slow(0.6, 0.1F), -0.42F + speaks * (0.14F + beat), -0.20F - 0.10F * speaks}, {0.5F, -1, 0.5F}, 0.5F, stance, stood);
        turn_head(0.10F * slow(0.23, 0), 0.05F * slow(0.7, 0.2F), stood);
        break;
    }
    case Doing::listens: turn_head(0.16F * slow(0.08, 0), -0.07F + 0.10F * now_and_then(seconds, 3.1, 0.2F, of_own), stood); break;
    case Doing::reads:
        hold(right_, {-0.09F, -0.27F + 0.01F * slow(0.2, 0), -0.27F}, {0.45F, -1, 0.35F}, 0.95F, stance, stood);
        turn_head(0.08F, -0.48F + 0.03F * slow(0.11, 0), stood);
        break;
    case Doing::calls:
        hold(right_, {-0.055F, 0.11F, -0.06F}, {1, -0.6F, -0.5F}, 0.2F, stance, stood);
        turn_head(0.18F * slow(0.07, 0), -0.06F, stood);
        break;
    case Doing::looks: turn_head((of_own < 0.5F ? -1.0F : 1.0F) * (0.25F + 0.65F * now_and_then(seconds, 9, 0.45F, of_own)), 0.02F, stood); break;
    case Doing::drinks: {
        const float lifts = now_and_then(seconds, 11, 0.3F, of_own);
        hold(right_, {-0.05F - 0.07F * lifts, -0.24F + 0.25F * lifts, -0.27F + 0.05F * lifts}, {0.5F, -1, 0.4F}, 0.15F, stance, stood);
        turn_head(0, 0.12F * lifts, stood);
        break;
    }
    case Doing::pockets:
        for (const Arm& arm : {right_, left_}) {
            hold(arm, {0.01F, -0.47F, -0.02F}, {0.6F, 0, 1}, 0, stance, stood);
        }
        turn_head(0.25F * slow(0.06, 0), 0, stood);
        break;
    case Doing::folded:
        hold(right_, {-0.27F, -0.25F, -0.215F}, {0.7F, -1, 0.1F}, 0.2F, stance, stood), hold(left_, {-0.27F, -0.215F, -0.245F}, {0.7F, -1, 0.1F}, 0.2F, stance, stood);
        turn_head(0.3F * slow(0.05, 0), 0, stood);
        break;
    }
}

}  // namespace street
