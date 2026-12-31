#include "engine/animation/pace.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace engine {

float pace_of(const Skeleton& skeleton, const Clip& clip, std::span<const std::uint32_t> soles) {
    constexpr int kParts = 240;
    constexpr float kStands = 0.02F;  // metres above the lowest that it ever is: so far a sole counts as on the ground
    if (soles.empty() || clip.seconds() <= 0) {
        return 0;
    }
    std::vector<BonePose> stance(skeleton.bones.size());
    std::vector<Vec3> where;  // of all soles at the first moment, then at the next ...
    where.reserve(soles.size() * (kParts + 1));
    for (int i = 0; i <= kParts; ++i) {
        clip.sample(clip.seconds() * static_cast<float>(i) / kParts, stance);
        stand(skeleton, stance, stance);
        for (const std::uint32_t sole : soles) {
            where.push_back(stance[sole].at);
        }
    }
    // An ankle is higher than toes are, even while both stand.
    std::vector<float> lowest(soles.size(), 1e9F);
    for (std::size_t i = 0; i < where.size(); ++i) {
        lowest[i % soles.size()] = std::min(lowest[i % soles.size()], where[i].y);
    }
    Vec3 went{};
    int counted = 0;
    for (std::size_t i = soles.size(); i < where.size(); i += soles.size()) {
        std::size_t best = 0;
        const auto above = [&](std::size_t k) { return std::max(where[i + k].y, where[i + k - soles.size()].y) - lowest[k]; };
        for (std::size_t k = 1; k < soles.size(); ++k) {
            best = above(k) < above(best) ? k : best;
        }
        if (above(best) < kStands) {
            went = went + (where[i + best] - where[i + best - soles.size()]), ++counted;
        }
    }
    return counted == 0 ? 0 : std::hypot(went.x, went.z) / static_cast<float>(counted) * kParts / clip.seconds();
}

}  // namespace engine
