#include "engine/render/snapshot_parts.hpp"

#include <stdexcept>
#include <string>

namespace engine {

void SnapshotParts::must_be_among(std::span<const PartKind> kinds) const {
    for (const Held& one : held_) {
        if (!one.empty(one.data) && !std::ranges::contains(kinds, PartKind(one.data.type()))) {
            throw std::invalid_argument(std::string("a snapshot holds something that this renderer cannot draw: ") + one.data.type().name());
        }
    }
}

}  // namespace engine
