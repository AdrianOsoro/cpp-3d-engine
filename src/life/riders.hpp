// Players who ride: each gets a seat that moves with the vehicle, and is set down on the pavement or platform.
#pragma once

#include <functional>
#include <map>
#include <string>

#include "life/buses.hpp"
#include "life/guided.hpp"
#include "life/part.hpp"
#include "life/stops.hpp"

namespace transit {

class Riders {
public:
    void step(Scene& scene, Guided& guided, const Buses& buses, const Stops& stops);

    struct Rider {
        std::uint64_t key;         // of the vehicle
        ThingId seat = 0;
        std::size_t place = 0;     // which of the vehicle's seats
        int got_on = -1;           // the stop
        bool gets_off = true;      // at the next stop; otherwise at the one after that
        bool moved = false;        // it has left the stop where the rider got on
        Spot at{};                 // of the seat
    };
    const std::map<std::string, Rider>& riders() const { return riders_; }

private:
    void set_down(Scene& scene, const std::string& player, const Rider& rider, const Stops& stops, int stop);
    std::map<std::string, Rider> riders_;
};

}  // namespace transit
