// What public transport is made of: trains, trams, buses' doors, aircraft, balloons, ferries, barriers. All invented.
// Models are found by name, so that a better one with the same name can take the place of any of these.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "life/vehicles.hpp"

namespace transit {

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
    enum class Attitude : std::uint8_t {
        follows,  // it points along its line, up and down too
        level,    // it turns with its line but never tips, like a helicopter
        steady,   // it never turns, like a balloon
        banks,    // like `follows`, and it leans into its turns
    } attitude = Attitude::follows;
    // For those that bank: the same model with its nose where the left was. Tipping that one makes it lean, smoothly.
    std::uint16_t sideways = kNoLook;
    std::uint16_t rotor = kNoLook;  // turns above it
    double rotor_y = 0;
    bool flipped = false;       // it stands the other way round, as the last car of a train does
    std::uint16_t badge = kNoLook;  // its route number, laid over it
};

struct Consist {
    std::vector<Car> cars;      // the first one leads
    double length() const;
};

inline constexpr int kBusLines = 9;  // their numbers begin with 1
// Adds every model, and the kinds of road vehicle that only run on lines, to the fleet.
void add_transit_models(Fleet& fleet);
std::uint16_t look_named(const Fleet& fleet, std::string_view name);  // throws if there is none

Consist express_train(const Fleet& fleet, int livery, int cars);   // counts both engines
Consist local_train(const Fleet& fleet, int livery, int cars);
Consist freight_train(const Fleet& fleet, std::uint64_t seed, int wagons);
Consist metro_train(const Fleet& fleet, int livery, int cars);
// Trams with their route number at both ends, for the numbers in kTramRoutes and 0 for none.
enum class TramType : std::uint8_t {
    old,       // green and cream, one car with its doors in the middle
    single,    // a plain one of the eighties
    modern,    // three low, white and green sections
};
inline constexpr std::array<int, 15> kTramRoutes{1, 11, 16, 19, 48, 57, 59, 64, 67, 70, 72, 75, 86, 96, 109};
Consist tram(const Fleet& fleet, TramType type, int route);

// Aircraft: one piece each.
Consist airliner(const Fleet& fleet, int livery);
Consist propeller_plane(const Fleet& fleet, int livery);
Consist glider(const Fleet& fleet);
Consist seaplane(const Fleet& fleet);
Consist helicopter(const Fleet& fleet, int livery);
Consist balloon(const Fleet& fleet, int livery);
Consist distant_airliner(const Fleet& fleet);  // small, with a trail, for high above

Consist ferry(const Fleet& fleet, int livery);
Consist river_boat(const Fleet& fleet, int livery);

inline constexpr int kTrainLiveries = 3, kPlaneLiveries = 3, kBalloonLiveries = 4, kBoatLiveries = 2;

}  // namespace transit
