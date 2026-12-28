// How something that a player drives moves over the ground or the water: pure rules, with the ground, the other bodies
// and the keys given.
#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

#include "life/traffic.hpp"
#include "life/vehicles.hpp"
#include "play/orders.hpp"
#include "play/terrain.hpp"

namespace play {

enum class Medium : std::uint8_t { road, water, hooves };

// What the driver of each kind can do; found by name and measures, so that new kinds work as well.
struct Handling {
    Medium medium = Medium::road;
    double top_speed = 15, off_road = 0.5;  // on rough ground, a share of the top speed
    double speed_up = 5, brake = 11, reverse = 4;
    double sharpest = 0.6;                  // radians of the front wheels, when slow
    double climb = 1.05;                    // the highest step it takes
    // Where people sit: to the left, up from the ground, ahead of the middle. The first is the driver.
    struct SeatAt {
        double left, up, ahead;
    };
    std::vector<SeatAt> seats;
};
Handling handling_of(const VehicleKind& kind);

struct Ride {
    double x = 0, z = 0;
    double yaw = 0;                   // radians: 0 south, a quarter turn west
    double speed = 0;                 // below 0 when it goes backwards
    double steer = 0;                 // from -1 left to 1 right
    double front_y = 0, rear_y = 0;   // under the axles
    double front_fall = 0, rear_fall = 0;
    double bump = 0;                  // speed lost in a collision in the last step
};

double along_x(const Ride& ride);
double along_z(const Ride& ride);
Body body_of(const Ride& ride, const VehicleKind& kind);
Spot model_place_of(const VehicleKind& kind, const Body& body);
Spot seat_place(const Handling::SeatAt& seat, const Body& body);

// `others` are the bodies near it, without itself.
void drive(Ride& ride, const VehicleKind& kind, const Handling& handling, const Keys& keys, double seconds, const Terrain& terrain, std::span<const Body> others);

// How badly it is stuck in walls, water, steps or others: 0 if it stands free.
int hits(const Ride& ride, const VehicleKind& kind, const Handling& handling, const Terrain& terrain, std::span<const Body> others);

// Where someone who gets out can stand: beside it if possible, never in a wall or in another body. `left` prefers that side.
struct WayOut {
    Spot at;
    float yaw;
};
WayOut way_out(const Body& body, double from_left, const Terrain& terrain, std::span<const Body> others);
// Is there room for a person here? Gives the height of the feet.
std::optional<double> standing_room(double x, double z, double near_y, const Terrain& terrain);

}  // namespace play
