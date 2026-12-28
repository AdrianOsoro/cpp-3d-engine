// Who sits where. A seat is an invisible thing of its own that is moved in step with whatever carries it, so that a
// driver, a passenger and someone in a lift are all alike.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "life/orders.hpp"
#include "play/orders.hpp"

namespace play {

enum class Carrier : std::uint8_t { machine, traffic, lift };

struct Sitter {
    ThingId seat = 0;
    Carrier carrier = Carrier::machine;
    ThingId on = 0;       // the machine, vehicle or lift
    std::size_t place = 0;  // which of its seats; 0 drives
    Spot at;
    float yaw = 0;
    double since = 0;
};

class Seats {
public:
    Seats(std::uint16_t seat_model, std::vector<Step>& slow_steps) : model_(seat_model), slow_steps_(slow_steps) {}

    // False if this player sits already.
    bool sit(const std::string& player, Sitter sitter, const Spot& refuge, PlayOrders& orders);
    // In step with a vehicle of the ordinary traffic, or in that of things that are moved twice as often.
    void move(const std::string& player, const Spot& to, float yaw, PlayOrders& orders);
    void refuge(const std::string& player, const Spot& refuge, PlayOrders& orders);
    void stand_up(const std::string& player, const Spot& at, float yaw, PlayOrders& orders);
    // They are out already: gone from the server, or put down by it.
    void vacate(const std::string& player, PlayOrders& orders);

    const Sitter* find(const std::string& player) const;
    bool is_taken(Carrier carrier, ThingId on, std::size_t place) const;
    int count(Carrier carrier, ThingId on) const;
    std::vector<std::string> on(Carrier carrier, ThingId on) const;
    const std::map<std::string, Sitter>& all() const { return sitters_; }

private:
    std::uint16_t model_;
    std::vector<Step>& slow_steps_;
    std::map<std::string, Sitter> sitters_;
};

}  // namespace play
