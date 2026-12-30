// What moves inside a creature or a machine: bones, each hanging from another. A stance says how all of them lie at one moment, each as seen from the one
// it hangs from; so an elbow that bends takes the hand along.
//
//   clip.sample(seconds, stance);           // clip.hpp: what was recorded; blend.hpp mixes several, acting.hpp chooses between them
//   stand(skeleton, stance, stood);         // where each bone is in the model
//   reach(...)                              // limb.hpp: a foot onto a step, a hand to a handle
//   skin(skeleton, stood, matrices);        // for the graphics card
//
// A stance is a plain list with one BonePose for each bone, and belongs to whoever asks. Nothing here takes memory while a game runs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"

namespace engine {

inline constexpr std::uint32_t kNoBone = std::numeric_limits<std::uint32_t>::max();
inline constexpr std::size_t kMostBones = 256;  // a corner of a skin names its bones with one byte each

struct BonePose {  // made larger, then turned, then shifted. One size for all ways: bones that are stretched one way only would lean what hangs from them
    Vec3 at;
    Quat turn;
    float size = 1;
    constexpr Vec3 put(Vec3 v) const { return at + turned(turn, v * size); }
    friend constexpr BonePose operator*(const BonePose& outer, const BonePose& inner) { return {outer.put(inner.at), outer.turn * inner.turn, outer.size * inner.size}; }
    friend constexpr bool operator==(const BonePose&, const BonePose&) = default;
};
static_assert(sizeof(BonePose) == 32);
constexpr BonePose inverse(const BonePose& p) { return {turned(back(p.turn), p.at * (-1 / p.size)), back(p.turn), 1 / p.size}; }

struct Bone {
    std::string name;
    std::uint32_t parent = kNoBone;  // comes before it in the list
    BonePose rest;                   // as it was modelled, from its parent
    BonePose unbind;                 // from the model to the bone, as the skin was laid round it: skin() undoes that first
    friend bool operator==(const Bone&, const Bone&) = default;
};
struct Skeleton {
    std::vector<Bone> bones;
    std::optional<std::uint32_t> find(std::string_view name) const;
    std::uint32_t bone(std::string_view name) const;  // throws std::invalid_argument, naming it, if there is none
    std::vector<BonePose> rest() const;
    friend bool operator==(const Skeleton&, const Skeleton&) = default;
};
// Throws std::invalid_argument if a parent does not come first, there are too many bones, or a number is not finite, a turn no turn or a size not above 0.
void must_fit(const Skeleton& skeleton);

// Where each bone is as seen from the model. `out` may be `stance` itself. `first`: those before it are right already.
void stand(const Skeleton& skeleton, std::span<const BonePose> stance, std::span<BonePose> out, std::uint32_t first = 0);
// What moves each corner of the skin from where it was modelled to where it is now.
void skin(const Skeleton& skeleton, std::span<const BonePose> stood, std::span<Placement> out);

// `part` of the way from a to b, straight and then made a turn again ("nlerp"): the shorter way round, along the same turns as between(), only not quite as
// evenly. A third of its time, and nobody sees the difference between two moments of a walk.
inline Quat mixed(Quat a, Quat b, float part) {
    const float of_a = 1 - part, of_b = dot(a, b) < 0 ? -part : part;  // -b is the same turn as b, and nearer
    return evened(Quat{a.x * of_a + b.x * of_b, a.y * of_a + b.y * of_b, a.z * of_a + b.z * of_b, a.w * of_a + b.w * of_b});
}
inline BonePose mixed(const BonePose& a, const BonePose& b, float part) { return {a.at + (b.at - a.at) * part, mixed(a.turn, b.turn, part), a.size + (b.size - a.size) * part}; }

}  // namespace engine
