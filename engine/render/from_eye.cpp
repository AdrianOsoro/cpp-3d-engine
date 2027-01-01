#include "engine/render/from_eye.hpp"

#include "engine/base/must.hpp"
#include "engine/render/snapshot.hpp"

namespace engine {

void from_eye(const Snapshot& snapshot, std::span<const std::uint32_t> instances, Place eye, std::span<Placement> out) {
    ENGINE_MUST(instances.size() == out.size());
    const auto at = snapshot.places();
    const auto turn = snapshot.turns();
    const auto size = snapshot.sizes();
    for (std::size_t i = 0; i < instances.size(); ++i) {
        const std::uint32_t one = instances[i];
        out[i] = from_eye(at[one], turn[one], size[one], eye);
    }
}

}  // namespace engine
