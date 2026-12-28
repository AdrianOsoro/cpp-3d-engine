// What a grown person can walk on, stand on and reach in a finished region. Stricter than validate/walker.hpp, which asks
// what a player could manage: nobody here climbs on a counter or jumps over a chest to get somewhere.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "core/world.hpp"

namespace jobs {

class Survey {
public:
    explicit Survey(const World& world);

    // Heights count half blocks above bottom_y. The feet of someone who stands on the block at y are at 2 * (y + 1 - bottom_y).
    static constexpr int half_of(double y) { return static_cast<int>((y - bottom_y) * 2 + 0.5); }
    static constexpr double y_of(int half) { return bottom_y + half / 2.0; }

    bool can_stand(int x, int half, int z) const;
    // Marks what can be reached from here, if anything can; may be called for several places.
    void explore_from(int x, int half, int z);
    bool reached(int x, int half, int z) const;
    // The place to stand in this column nearest to `half`, at most `away` half blocks up or down; 0 if there is none.
    // `inside` asks only for places that can be reached.
    int feet_near(int x, int half, int z, int away, bool inside = true) const;

    bool under_sky(int x, int half, int z) const { return half / 2 + bottom_y > roof_[column(x, z)]; }
    bool is(int x, int y, int z, std::uint16_t what) const { return (traits(world_.get(x, y, z)) & what) != 0; }

    // What a block is, as far as people care. A block can be several of these.
    enum Trait : std::uint16_t {
        kLow = 1, kHigh = 2,      // fills its lower or upper half
        kNoFeet = 4,              // nobody stands on it
        kStair = 8,
        kRoadway = 16,            // paint and asphalt of roads
        kNatural = 32,            // earth, whose steps of a whole block people do climb
        kDoor = 64,
        kGreen = 128,
        kCounter = 256,           // its top is at hand height and things are laid on it
        kFoliage = 512
    };

private:
    std::size_t column(int x, int z) const { return static_cast<std::size_t>(z - world_.z0()) * region_size + static_cast<std::size_t>(x - world_.x0()); }
    std::size_t cell(int x, int half, int z) const { return column(x, z) * kHalves + static_cast<std::size_t>(half); }
    bool filled(int x, int half, int z) const;

    // Builders go on adding kinds of blocks, so what is new is looked at when it is met.
    std::uint16_t traits(BlockId id) const {
        if (id >= traits_.size()) {
            learn();
        }
        return traits_[id];
    }
    void learn() const;

    static constexpr int kHalves = 2 * (top_y - bottom_y);
    const World& world_;
    mutable std::vector<std::uint16_t> traits_;  // of each block state
    std::vector<std::int16_t> roof_;     // the highest thing in each column that keeps the rain off
    std::vector<bool> reached_;
};

}  // namespace jobs
