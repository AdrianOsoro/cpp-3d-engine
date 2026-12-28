// Lights the lamps of vehicles near a player: headlamps by night, brake lamps, signals before a bend, blue lights of the
// urgent, turned front wheels, and the doors of whoever is held at a stop. Each is a small model laid over the vehicle
// (see Show in vehicles.hpp), so nothing in the traffic itself has to know about it.
#pragma once

#include <array>
#include <map>

#include "life/part.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"

class VehicleLamps : public Part {
public:
    const char* name() const override { return "vehicle lamps"; }
    void step(Scene& scene) override;
    std::string summary() const override;

private:
    static constexpr std::size_t kDoors = kShows;
    struct Place {
        Spot at;
        float yaw = 0, pitch = 0;
        friend bool operator==(const Place&, const Place&) = default;
    };
    // What is laid over one vehicle or its trailer: a thing for each show, and one for the doors; 0 if it is not there.
    struct Overlay {
        std::array<ThingId, kShows + 1> things{};
        Place last;
        bool placed = false;
    };
    struct Dressed {
        Overlay vehicle, trailer;
        double speed = 0;
        double brakes_until = 0;
    };
    using Wanted = std::array<std::uint16_t, kShows + 1>;  // models, or kNoModel

    void lay(Scene& scene, Overlay& overlay, const Wanted& wanted, const Place& now);
    void take_off(Scene& scene, Overlay& overlay);

    std::map<ThingId, Dressed> dressed_;
    int things_ = 0;
};
