// Taxis: called, hailed, told where to go, and paid. The ordinary traffic drives them; here is only the way they take.
#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "play/driving.hpp"
#include "play/guide.hpp"
#include "play/ledger.hpp"
#include "play/orders.hpp"
#include "play/scene.hpp"
#include "play/seats.hpp"

namespace play {

struct LanePlace {
    int lane = -1;
    double along = 0, away = 1e9;
};
// The nearest place on a lane that taxis use.
std::optional<LanePlace> nearest_lane(const Network& network, const Spot& to, double within);

struct Route {
    Errand errand;
    double length = 0;
};
// The shortest way from a place on a lane to another; empty if there is none.
std::optional<Route> find_route(const Network& network, LanePlace from, LanePlace to, double wheelbase);

Coins fare_for(double blocks);

class Taxis {
public:
    Taxis(Seats& seats, Ledger& ledger, const Fleet& fleet) : seats_(seats), ledger_(ledger), fleet_(fleet) {}

    void call(const std::string& player, const PlayScene& scene, PlayOrders& orders);
    // The player looks at a taxi from afar and waves. False if there is none.
    bool wave(const Viewer& viewer, const PlayScene& scene, PlayOrders& orders);
    // A click on a vehicle of the traffic, taxi or not. False if it is not one.
    bool clicked(const std::string& player, ThingId vehicle, const PlayScene& scene, PlayOrders& orders);
    bool picked(const PlayerEvent& event, const PlayScene& scene, PlayOrders& orders);
    void hear(const PlayNews& news, PlayOrders& orders);  // journeys
    void sent(const PlayerEvent& event, PlayOrders& orders);
    void step(const PlayScene& scene, PlayOrders& orders);
    bool wants_out(const std::string& player, const PlayScene& scene, PlayOrders& orders);
    void settle_up();  // every journey that is not over is paid back
    void forget(const std::string& player, const PlayScene& scene);

    // Must this vehicle not be taken off the road?
    bool is_needed(ThingId vehicle) const;
    std::vector<ThingId> new_vehicles;  // put on the road here; whoever draws the traffic must make them appear
    std::function<std::uint32_t()> next_menu;
    std::function<WayOut(const Body&, double)> way_out;

private:
    struct Trip {
        ThingId vehicle = 0;
        enum class Part : std::uint8_t { coming, waiting, aboard, driving, lift } part = Part::coming;
        double since = 0, said = 0;
        Coins paid = 0;
        double length = 0;
        KnownPlace to;
        Spot stop;
    };
    struct Offer {
        std::uint32_t menu;
        std::vector<KnownPlace> places;
    };
    struct Transfer {
        Coins paid;
        std::string name;
        double since;
        bool ordered = false;
    };
    const Vehicle* vehicle(ThingId id, const PlayScene& scene) const;
    bool is_taxi(const Vehicle& v) const { return fleet_.kinds[static_cast<std::size_t>(v.kind)].name.contains("taxi"); }
    bool send_to(ThingId id, const Spot& to, const PlayScene& scene, double& length, Spot& stop) const;
    bool board(const std::string& player, const Vehicle& v, const PlayScene& scene, PlayOrders& orders);
    void offer(const std::string& player, const PlayScene& scene, PlayOrders& orders);
    void end(const std::string& player, const PlayScene& scene, PlayOrders& orders);
    void say(const std::string& player, std::string text, PlayOrders& orders) const { orders.words.push_back({player, Where::chat, std::move(text)}); }

    Seats& seats_;
    Ledger& ledger_;
    const Fleet& fleet_;
    std::map<std::string, Trip> trips_;
    std::map<std::string, Offer> offers_;
    std::map<std::string, Transfer> transfers_;
    std::set<std::string> stopping_, wants_out_soon_;
    std::vector<std::string> journeys_;  // in the order of the journeys last sent
};

}  // namespace play
