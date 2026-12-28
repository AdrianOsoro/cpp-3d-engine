// The heights of the railways, worked out along whole lines. A train climbs so gently that a rise over a street begins hundreds
// of blocks away, further than a tile knows the land behind its border; so this is done once for all tiles together.
#pragma once

#include <cstdint>
#include <map>
#include <vector>

#include "real/tile.hpp"

namespace real {

using RailLevels = std::map<std::int64_t, std::vector<float>>;  // for each way, at each of its points: metres above the sea

struct RailInput {
    std::map<std::int64_t, Way> rails;    // every train way once
    std::map<std::int64_t, Way> crossed;  // roads, trams and paths
    std::vector<Outline> platforms;       // and stations: along them and inside them the rails are level
};
RailLevels rail_levels(const RailInput& input);

// Where the heights break one of the rules they should keep. Nothing is hidden: the tool prints all of them.
struct RailProblem {
    enum class Kind : std::uint8_t { steep, low_bridge, shallow_tunnel, crossing } kind{};
    std::int64_t way = 0;
    Metres at;
    float amount = 0;  // the grade, or the step where two ways meet; the clear height; the cover above the rails; the step between rails and street
};
inline constexpr float kSteepest = 1 / 30.f, kClearBelow = 5.5f, kTunnelRoom = 5, kCrossingStep = 2;
std::vector<RailProblem> rail_problems(const RailInput& input, const RailLevels& levels);

}  // namespace real
