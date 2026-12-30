#include "engine/animation/skeleton.hpp"

#include <cmath>
#include <format>
#include <stdexcept>

#include "engine/base/must.hpp"

namespace engine {

std::optional<std::uint32_t> Skeleton::find(std::string_view name) const {
    for (std::uint32_t i = 0; i < bones.size(); ++i) {
        if (bones[i].name == name) {
            return i;
        }
    }
    return std::nullopt;
}

std::uint32_t Skeleton::bone(std::string_view name) const {
    const auto found = find(name);
    return found ? *found : throw std::invalid_argument(std::format("the skeleton has no bone '{}'", name));
}

std::vector<BonePose> Skeleton::rest() const {
    std::vector<BonePose> out;
    out.reserve(bones.size());
    for (const Bone& bone : bones) {
        out.push_back(bone.rest);
    }
    return out;
}

void must_fit(const Skeleton& skeleton) {
    if (skeleton.bones.size() > kMostBones) {
        throw std::invalid_argument(std::format("a skeleton has {} bones, and {} is the most", skeleton.bones.size(), kMostBones));
    }
    const auto right = [](const BonePose& pose) {
        const float length = dot(pose.turn, pose.turn);  // not finite if one of its numbers is not
        return std::isfinite(dot(pose.at, pose.at)) && std::abs(length - 1) < 1e-3F && pose.size > 1e-6F && pose.size < 1e6F;
    };
    for (std::size_t i = 0; i < skeleton.bones.size(); ++i) {
        const Bone& bone = skeleton.bones[i];
        if (bone.parent != kNoBone && bone.parent >= i) {
            throw std::invalid_argument(std::format("the bone '{}' hangs from one that does not come before it", bone.name));
        }
        if (!right(bone.rest) || !right(bone.unbind)) {
            throw std::invalid_argument(std::format("the bone '{}' lies nowhere", bone.name));
        }
    }
}

void stand(const Skeleton& skeleton, std::span<const BonePose> stance, std::span<BonePose> out, std::uint32_t first) {
    ENGINE_MUST(stance.size() == skeleton.bones.size() && out.size() == stance.size());
    for (std::size_t i = first; i < stance.size(); ++i) {
        const std::uint32_t parent = skeleton.bones[i].parent;
        out[i] = parent == kNoBone ? stance[i] : out[parent] * stance[i];
    }
}

void skin(const Skeleton& skeleton, std::span<const BonePose> stood, std::span<Placement> out) {
    ENGINE_MUST(stood.size() == skeleton.bones.size() && out.size() == stood.size());
    for (std::size_t i = 0; i < stood.size(); ++i) {
        const BonePose moved = stood[i] * skeleton.bones[i].unbind;
        out[i] = placement(Local{moved.at, moved.turn});
        for (const std::size_t row : {0U, 4U, 8U}) {
            out[i].m[row] *= moved.size, out[i].m[row + 1] *= moved.size, out[i].m[row + 2] *= moved.size;
        }
    }
}

}  // namespace engine
