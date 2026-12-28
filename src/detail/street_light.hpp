// Light outdoors at night, as the game would work it out from the lamps, and the filling in of what they leave dark.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "core/world.hpp"

// The light of every lamp that is not in a room: windows may be dark, so pavements must not count on them.
class NightLight {
public:
    explicit NightLight(const World& world);

    int at(int x, int y, int z) const { return world_.inside(x, y, z) ? light_[index(x, y, z)] : 0; }
    bool is_open(int x, int y, int z) const { return open_[world_.get(x, y, z)]; }  // light passes
    // A lamp of this strength is added; the world itself does not change.
    void add(Vec3 lamp, int strength);
    long lamps() const { return lamps_; }
    // A roof above, and something within 16 blocks on each side; the same rule as FIND_BLOCKS in PROTOCOL.md.
    bool in_room(int x, int y, int z) const;

private:
    using Queue = std::array<std::vector<Vec3>, 16>;
    void spread(Queue& queue);
    std::size_t index(int x, int y, int z) const {
        return (static_cast<std::size_t>(y - bottom_y) * region_size + static_cast<std::size_t>(z - world_.z0())) * region_size + static_cast<std::size_t>(x - world_.x0());
    }

    const World& world_;
    std::vector<bool> open_, leaves_, empty_;
    std::vector<int> glows_;
    std::vector<std::uint8_t> light_;
    long lamps_ = 0;
};

inline constexpr int kLeastStreetLight = 5;  // of the game's 15 steps

// Hangs the game's invisible light blocks over paved ground that would be darker than that at night. Lawns, water,
// woods and rooms stay dark. `ground` gives the height of the paving in each column, or a number below the world for none. Do this
// last: anything built afterwards could stand in the light. Returns how many it needed.
int light_up_paving(World& world, const std::function<int(int, int)>& ground);
