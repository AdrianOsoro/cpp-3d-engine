// How bright it is at night: light from lamps, spreading from block to block and fading by one each time, as in the game.
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "core/world.hpp"

int light_from(std::string_view state);        // 0 to 15
bool stops_light(std::string_view state);      // full, opaque blocks

class LampLight {
public:
    // Looks at the box between two corners, both included. Lamps outside it do not count.
    LampLight(const World& world, Vec3 low, Vec3 high);
    int at(int x, int y, int z) const;

private:
    std::size_t index(int x, int y, int z) const {
        return (static_cast<std::size_t>(y - low_.y) * static_cast<std::size_t>(high_.z - low_.z + 1) + static_cast<std::size_t>(z - low_.z)) * static_cast<std::size_t>(high_.x - low_.x + 1) + static_cast<std::size_t>(x - low_.x);
    }
    bool within(int x, int y, int z) const { return x >= low_.x && x <= high_.x && y >= low_.y && y <= high_.y && z >= low_.z && z <= high_.z; }
    Vec3 low_, high_;
    std::vector<std::uint8_t> level_;
};
