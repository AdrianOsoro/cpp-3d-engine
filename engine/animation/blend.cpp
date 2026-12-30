#include "engine/animation/blend.hpp"

#include <algorithm>

#include "engine/base/must.hpp"

namespace engine {

void blend(std::span<const BonePose> to, float share, std::span<const float> mask, std::span<BonePose> into) {
    ENGINE_MUST(to.size() == into.size() && (mask.empty() || mask.size() == into.size()));
    for (std::size_t i = 0; i < into.size(); ++i) {
        const float part = mask.empty() ? share : share * mask[i];
        if (part >= 1) {
            into[i] = to[i];
        } else if (part > 0) {
            into[i] = mixed(into[i], to[i], part);
        }
    }
}

void difference(std::span<const BonePose> from, std::span<const BonePose> to, std::span<BonePose> out) {
    ENGINE_MUST(from.size() == to.size() && to.size() == out.size());
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = {to[i].at - from[i].at, back(from[i].turn) * to[i].turn, to[i].size / from[i].size};
    }
}

void add(std::span<const BonePose> difference, float share, std::span<const float> mask, std::span<BonePose> into) {
    ENGINE_MUST(difference.size() == into.size() && (mask.empty() || mask.size() == into.size()));
    for (std::size_t i = 0; i < into.size(); ++i) {
        const float part = mask.empty() ? share : share * mask[i];
        if (part > 0) {
            const BonePose more = mixed(BonePose{}, difference[i], part);
            into[i] = {into[i].at + more.at, evened(into[i].turn * more.turn), into[i].size * more.size};
        }
    }
}

std::vector<float> mask_from(const Skeleton& skeleton, std::uint32_t bone, int soft) {
    ENGINE_MUST(bone < skeleton.bones.size() && soft >= 1);
    std::vector<float> out(skeleton.bones.size(), 0);
    const float step = 1 / static_cast<float>(soft);
    out[bone] = step;
    for (std::size_t i = bone + 1; i < out.size(); ++i) {
        const std::uint32_t parent = skeleton.bones[i].parent;
        if (parent != kNoBone && out[parent] > 0) {
            out[i] = std::min(out[parent] + step, 1.0F);
        }
    }
    return out;
}

}  // namespace engine
