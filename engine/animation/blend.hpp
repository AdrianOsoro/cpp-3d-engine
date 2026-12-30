// Several stances made into one. A mask says for each bone how much of it counts, from 0 to 1; an empty one means all of it.
#pragma once

#include <span>
#include <vector>

#include "engine/animation/skeleton.hpp"

namespace engine {

// `into` goes `share` of the way to `to`.
void blend(std::span<const BonePose> to, float share, std::span<const float> mask, std::span<BonePose> into);
// Movements to put on top of others, a breath or a flinch: only what differs from `from` is kept, and later added to whatever the bones do then.
void difference(std::span<const BonePose> from, std::span<const BonePose> to, std::span<BonePose> out);
void add(std::span<const BonePose> difference, float share, std::span<const float> mask, std::span<BonePose> into);

// 1 for a bone and all that hangs from it. It begins softly: the bone itself has 1 / `soft` of it, the next 2 / `soft` ..., so that a waving arm does not
// break off from a walking hip.
std::vector<float> mask_from(const Skeleton& skeleton, std::uint32_t bone, int soft = 1);

}  // namespace engine
