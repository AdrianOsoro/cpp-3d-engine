// How fast somebody has to go for the feet not to slide, measured from the movement alone.
#include <array>
#include <cmath>
#include <print>
#include <vector>

#include "engine/animation/pace.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

enum : std::uint32_t { hips, left, right, kBones };

Skeleton make_skeleton() {
    Skeleton out;
    out.bones = {{.name = "hips", .parent = kNoBone, .rest = {{0, 1, 0}, {}, 1}, .unbind = {}},
                 {.name = "left foot", .parent = hips, .rest = {{0.1F, -0.9F, 0}, {}, 1}, .unbind = {}},
                 {.name = "right foot", .parent = hips, .rest = {{-0.1F, -0.9F, 0}, {}, 1}, .unbind = {}}};
    return out;
}

// Each foot is on the ground for `stands` of a round, goes back `stride` metres in that time, and comes forward again through the air.
Clip steps(const Skeleton& skeleton, float seconds, float stride, float stands, Vec3 back) {
    RawClip raw{.name = "steps", .a_second = 60, .moments = {}};
    const int moments = static_cast<int>(std::lround(seconds * 60));
    for (int m = 0; m <= moments; ++m) {
        std::vector<BonePose> now = skeleton.rest();
        for (const std::uint32_t foot : {left, right}) {
            const float round = std::fmod(static_cast<float>(m) / static_cast<float>(moments) + (foot == left ? 0.0F : 0.5F), 1.0F);
            const bool on_ground = round < stands;
            const float along = on_ground ? round / stands : 1 - (round - stands) / (1 - stands);
            now[foot].at = now[foot].at + back * (stride * (along - 0.5F));
            now[foot].at.y += on_ground ? 0 : 0.15F * std::sin(3.14159265F * (round - stands) / (1 - stands));
        }
        raw.moments.insert(raw.moments.end(), now.begin(), now.end());
    }
    return Clip(skeleton, raw);
}

}  // namespace

int main() {
    const Skeleton skeleton = make_skeleton();
    constexpr std::array<std::uint32_t, 2> kSoles{left, right};
    struct Gait {
        const char* name;
        float seconds, stride, stands;
        Vec3 back;
    };
    // The last two are in the air between their steps, as runners are, and the last goes aslant.
    for (const Gait& g : {Gait{"a walk", 1.0F, 0.7F, 0.6F, {0, 0, 1}}, {"a slow one", 1.6F, 0.4F, 0.65F, {0, 0, 1}}, {"a run", 0.7F, 0.8F, 0.35F, {0, 0, 1}}, {"a run aslant", 0.7F, 0.8F, 0.35F, {0.6F, 0, 0.8F}}}) {
        const float is = g.stride / (g.stands * g.seconds), found = pace_of(skeleton, steps(skeleton, g.seconds, g.stride, g.stands, g.back), kSoles);
        std::println("{}: {:.3f} m/s, measured {:.3f}", g.name, is, found);
        CHECK(std::abs(found - is) < 0.03F * is);
    }
    CHECK(pace_of(skeleton, steps(skeleton, 1, 0, 0.6F, {0, 0, 1}), kSoles) < 0.001F);  // steps on the spot
    CHECK(pace_of(skeleton, steps(skeleton, 1, 0.7F, 0.6F, {0, 0, 1}), {}) == 0);
}
