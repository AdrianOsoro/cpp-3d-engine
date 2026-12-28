// How an airport is laid out along its runway. In its own coordinates x runs along the runway and z from the road side
// to the far side of the runway.
#pragma once

#include <array>

#include "country/airsea.hpp"
#include "country/draft.hpp"

namespace airsea {

// Which way round a long site lies: its origin, where x and z point, and how long and deep it is.
struct Lie {
    int x, z;
    Dir along, across;
    int length, depth;
    bool front_is_end;  // the road comes to the end where x is 0, not to the long side
    double world_x(double lx, double lz) const { return x + 0.5 + dx(along) * lx + dx(across) * lz; }
    double world_z(double lx, double lz) const { return z + 0.5 + dz(along) * lx + dz(across) * lz; }
};
Lie lie_of(const Site& site);
Draft draft_of(World& world, const Site& site, const Lie& lie);
double local_x(const Lie& lie, double wx, double wz);

inline constexpr int kLaneFrom = 16, kLaneTo = 22;     // the road in front of the terminal
inline constexpr int kTerminalX = 122, kTerminalZ = 27;
inline constexpr int kTerminalLength = 132, kTerminalDepth = 22;
inline constexpr int kUpperFloor = 5;                  // level with the cabins of the larger airliners
inline constexpr int kNoseLine = 53;
inline constexpr int kApronTo = 99;
inline constexpr int kTaxiway = 103;                   // middle line; 3 to each side
inline constexpr int kRunway = 118;                    // middle line; 8 to each side
inline constexpr int kRunwayHalf = 8;
inline constexpr int kRunwayEnd = 16;                  // from the site's end to the threshold

struct StandPlan {
    int x;  // the aircraft's middle line
    Aircraft kind;
    bool taken;
    bool bridge;
};
inline constexpr std::array kStands{StandPlan{148, Aircraft::wide_airliner, true, true}, StandPlan{188, Aircraft::airliner, true, true},
                                    StandPlan{217, Aircraft::regional_jet, true, false}, StandPlan{246, Aircraft::airliner, false, true}};
inline constexpr int kFreighterX = 100;
inline constexpr int kTowerX = 74, kTowerZ = 36;       // the middle of the control tower
inline constexpr int kTowerTop = 34;                   // the floor of its glass room
inline constexpr int kFireX = 260, kFireZ = 27;        // the fire station's corner

// The building with check-in, security, lounges, gates and a viewing floor. Its draft's origin is its landside corner.
void build_terminal(const Draft& draft, std::uint64_t seed);

}  // namespace airsea
