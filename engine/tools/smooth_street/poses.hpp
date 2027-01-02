// What people do with their hands and heads besides walking and standing: laid over a recorded movement, so their weight still shifts and their feet still step.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "engine/animation/limb.hpp"
#include "engine/animation/skeleton.hpp"

namespace street {

enum class Doing : std::uint8_t {
    nothing,
    talks,     // one hand goes along with what is said
    listens,   // and nods now and then
    reads,     // what is on the phone in the right hand, held before the chest
    calls,     // the phone at the ear
    looks,     // for the tram, to one side and the other
    drinks,    // holds a cup, and lifts it at times
    pockets,   // both hands at the hips
    folded,    // the arms before the chest
    carries,   // something in the left hand, so that arm swings less
};

class Poser {
public:
    explicit Poser(const engine::Skeleton& skeleton);
    // `stance` and `stood` (see stand()) are right before and afterwards. `of_own`: from 0 to 1, so that no two do the same in the same way.
    void lay(Doing what, double seconds, float of_own, std::span<engine::BonePose> stance, std::span<engine::BonePose> stood) const;
    // How much the arms swing, 1 as recorded, and how far somebody leans forward, in radians. Before stand().
    void walk_as(float swing, float lean, std::span<engine::BonePose> stance) const;

private:
    struct Arm {
        engine::Limb limb;
        float side;  // 1: to +x
    };
    void hold(const Arm& arm, engine::Vec3 from_shoulder, engine::Vec3 elbow, float twist, std::span<engine::BonePose> stance, std::span<engine::BonePose> stood) const;
    void turn_head(float right, float up, std::span<engine::BonePose> stood) const;
    const engine::Skeleton& skeleton_;
    Arm right_, left_;
    std::uint32_t head_, spine_;
    std::vector<engine::BonePose> hangs_;  // both arms, as they hang
};

}  // namespace street
