// What public transport is made of: trains, trams, buses' doors, aircraft, balloons, ferries, barriers. All invented.
// Models are found by name, so that a better one with the same name can take the place of any of these.
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "life/vehicles.hpp"

inline constexpr std::uint16_t kNoLook = 0xffff;

// One rigid piece of a vehicle. `ahead` and `left` count from the middle of the whole vehicle and of this piece.
struct Car {
    std::uint16_t look = kNoLook;
    double ahead = 0;           // of its middle, from the vehicle's middle
    double length = 0, width = 0;
    double base = 0;            // between the two points it stands on
    double floor = 0;           // height of the floor above the line it moves along
    std::vector<double> doors;  // ahead of this piece's middle; on both sides
    std::uint16_t open_left = kNoLook, open_right = kNoLook;  // laid over it while the doors of a side are open
    std::vector<Spot> seats;    // x to the left, y above the line, z ahead of this piece's middle
};

struct Consist {
    std::vector<Car> cars;      // the first one leads
    double length() const;
};

// Adds every model, and the kinds of road vehicle that only run on lines, to the fleet.
void add_transit_models(Fleet& fleet);
std::uint16_t look_named(const Fleet& fleet, std::string_view name);  // throws if there is none

Consist express_train(const Fleet& fleet, int livery, int cars);   // counts both engines
Consist local_train(const Fleet& fleet, int livery, int cars);
Consist freight_train(const Fleet& fleet, std::uint64_t seed, int wagons);
Consist metro_train(const Fleet& fleet, int livery, int cars);
Consist tram(const Fleet& fleet, int livery);

// Aircraft lean into their turns: one model for each of these angles, positive with the left wing low.
inline constexpr int kLeans = 7;
inline constexpr double kLeanStep = 9;
constexpr double lean_of(int index) { return (index - kLeans / 2) * kLeanStep; }

struct Craft {
    std::uint16_t looks[kLeans];
    double length, span, floor;
    std::vector<Spot> seats;
    double door = 0;            // ahead of its middle, on its left
    std::uint16_t rotor = kNoLook;
    double rotor_y = 0;
};
Craft airliner(const Fleet& fleet, int livery);
Craft propeller_plane(const Fleet& fleet, int livery);
Craft glider(const Fleet& fleet);
Craft seaplane(const Fleet& fleet);
Craft helicopter(const Fleet& fleet, int livery);
Craft balloon(const Fleet& fleet, int livery);
Craft distant_airliner(const Fleet& fleet);  // small, with a trail, for high above

Consist ferry(const Fleet& fleet, int livery);
Consist river_boat(const Fleet& fleet, int livery);

inline constexpr int kTrainLiveries = 3, kPlaneLiveries = 3, kBalloonLiveries = 4, kBoatLiveries = 2;
