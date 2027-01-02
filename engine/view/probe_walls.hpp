// Which of the eight probes round a point know anything of it. A wall of ten centimetres stands between two probes two metres apart, and without this the sun
// outside would light the room through it.
//
// The grid cuts the world into cubes with a probe at each corner. Where a wall goes through a cube, the cube is cut along that wall, and again along the next
// one, until in each piece every point sees the same probes: a small tree of planes. In most cubes nothing stands, and they need none. So a point right beside
// a wall is as surely on its own side as one in the middle of the room, however thin the wall is. Compared with the picture of depths round each probe of
// Majercik and others (2019), in six closed rooms with walls of 10 cm in full sun: that one let 3.4 % of the light outside through, 50 % at the worst place, in
// 459 KB; this lets 0.000 % through in 6 KB, and a look takes half as long.
//
// Only what is flat and large in its cube is a wall: a ball or a leaf would only break the light on other things into facets.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/maths.hpp"

namespace engine {

// How much each of the eight counts, from 0 to 1. Bit 0 of a probe's number is its step along x, then y, then z.
using ProbeShares = std::array<float, 8>;

class ProbeWalls {
public:
    static constexpr float kOutside = 0.5F;  // of a step: so far beyond the outermost probes their cubes still know what they say, for the ground lies a little below the lowest
    static constexpr int kMostCuts = 7;                 // one after another
    static constexpr std::size_t kMostInACube = 60;     // all in all
    static constexpr std::int32_t kWhole = std::numeric_limits<std::int32_t>::min();  // a cube, or a piece of one, whose probes all count
    // A plane, and what lies before and behind it: another cut, kWhole, or ~n for the piece n. In steps of the grid, from the cube's low corner.
    struct Cut {
        Vec3 normal;
        float far = 0;  // along `normal`
        std::int32_t before = 0, behind = 0;
    };

    ProbeWalls() = default;
    // `low`: where the first probe is, in the measure of `corners`: three for each triangle, anticlockwise seen from outside. `alive`: whether each probe may be
    // used at all. It is the same with any number of threads.
    ProbeWalls(Vec3 low, Int3 counts, float apart, std::span<const Vec3> corners, const std::function<bool(std::size_t)>& alive, Jobs& jobs);

    bool empty() const { return cubes_.empty(); }
    // `cube`: of its low corner. `at`: from there, in steps of the grid; it may lie outside by kOutside. Nullptr: all its probes count.
    const ProbeShares* shares(Int3 cube, Vec3 at) const;

    // For a painter's own copy. For each cube kWhole, or a number as in Cut; x goes fastest, then z, then y, one less each way than there are probes.
    std::span<const std::int32_t> cubes() const { return cubes_; }
    std::span<const Cut> cuts() const { return cuts_; }
    std::span<const ProbeShares> pieces() const { return pieces_; }

private:
    Int3 counts_{};  // of the cubes
    std::vector<std::int32_t> cubes_;
    std::vector<Cut> cuts_;
    std::vector<ProbeShares> pieces_;
};

}  // namespace engine
