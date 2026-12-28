// Boats and ships that cruise wherever the water is deep enough.
#pragma once

#include <vector>

#include "core/noise.hpp"
#include "life/network.hpp"
#include "life/traffic.hpp"

struct Ship {
    ThingId id = 0;
    int kind = 0;
    std::uint16_t look = 0;
    double x = 0, z = 0;
    double heading = 0;  // radians: 0 is east, a quarter turn is south
    double speed = 0;
    double whim = 0;     // which way it feels like turning
    double until_new_whim = 0;
};

class Shipping {
public:
    // Those that keep a timetable; the others stay well clear of them.
    void set_ferries(std::vector<Body> ferries) { ferries_ = std::move(ferries); }
    Shipping(const Network& network, const Fleet& fleet, std::uint64_t seed);
    void step(double seconds);
    bool place(double x, double z, int kind, ThingId id);
    void remove(std::size_t index) { ships_.erase(ships_.begin() + static_cast<std::ptrdiff_t>(index)); }
    const std::vector<Ship>& ships() const { return ships_; }
    Body body(const Ship& ship) const;

private:
    std::vector<Body> ferries_;
    const VehicleKind& kind(const Ship& s) const { return fleet_.kinds[static_cast<std::size_t>(s.kind)]; }
    bool open_water(double x, double z, double draught) const;
    bool clear_of_others(const Ship& ship, double x, double z) const;

    const Network& network_;
    const Fleet& fleet_;
    Rng rng_;
    std::vector<Ship> ships_;
};
