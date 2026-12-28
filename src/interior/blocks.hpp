// What the furnishing needs to know about blocks that already stand: can one walk through it, is it glass, is it a door.
#pragma once

#include <cstdint>
#include <vector>

#include "core/world.hpp"

namespace interior {

enum class Matter : std::uint8_t { air, passable, glass, door, solid, other };

Matter matter_of(std::string_view state);  // with or without "minecraft:"

class Blocks {
public:
    explicit Blocks(World& world) : world_(&world) {}
    World& world() const { return *world_; }
    Matter at(int x, int y, int z) const {
        const BlockId id = world_->get(x, y, z);
        while (known_.size() <= id) {
            known_.push_back(matter_of(world_->state(static_cast<BlockId>(known_.size()))));
        }
        return known_[id];
    }

private:
    World* world_;
    mutable std::vector<Matter> known_;
};

}  // namespace interior
