// Everything that players can do with the world: drive, ride, buy, take a lift, work, talk, look about. It hears what they
// did and answers with orders; it knows nothing about the network. The same scene and news always give the same orders.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "play/driving.hpp"
#include "play/guide.hpp"
#include "play/ledger.hpp"
#include "play/lifts.hpp"
#include "play/orders.hpp"
#include "play/scene.hpp"
#include "play/seats.hpp"
#include "play/taxi.hpp"
#include "play/terrain.hpp"
#include "play/trade.hpp"
#include "play/work.hpp"

namespace play {

// The few shapes this part needs besides the vehicles: a seat that cannot be seen, a lift's cabin, a parcel, litter, a ball.
Fleet with_play_models(Fleet fleet);

// Something with wheels, hooves or a hull that players can take. It stays where it is left until nobody is near.
struct Machine {
    ThingId id = 0;     // of its model; animals that belong to it follow, as with the ordinary traffic
    int kind = 0;
    std::uint16_t look = 0;
    std::vector<int> crew_types;
    Ride ride;
    bool drawn = false;
    Spot last;          // what was last sent
    float last_yaw = 0, last_pitch = 0;
    double abandoned = 0;
};

class Play {
public:
    Play(const Network& network, const Fleet& fleet, std::uint64_t seed);
    Play(const Play&) = delete;
    Play& operator=(const Play&) = delete;

    PlayOrders step(const PlayNews& news, const PlayScene& scene);

    // True while somebody steers or rides a lift, so that twice as many steps are worth their while.
    bool is_quick() const;
    // For the ordinary traffic and people, who must see what players drive.
    std::vector<Obstacle> obstacles() const;
    const std::vector<Body>& bodies() const { return bodies_; }
    bool is_needed(ThingId vehicle) const { return taxis_.is_needed(vehicle); }

    // Taken by Life after each step:
    std::vector<ThingId> take_new_vehicles();  // put on the road by us, to be drawn like the others
    std::vector<Step> take_slow_steps();       // of seats in vehicles of the ordinary traffic
    std::vector<Boarding> take_boardings();    // clicks and wishes to get off that are not ours: buses, trains, planes

    Ledger& ledger() { return ledger_; }
    const Ledger& ledger() const { return ledger_; }
    const Seats& seats() const { return seats_; }
    const std::vector<Machine>& machines() const { return machines_; }
    // Puts something to drive into the world. Its id is the one given; four are used.
    void add_machine(int kind, const Spot& at, double yaw, ThingId id);
    std::string summary() const;
    // Before the end, when no more answers will come: money for whatever was still on its way goes back.
    void settle_up();

private:
    struct Deal {
        std::string player;
        Shop shop;
        Spot at;
        Somebody who;
        double until = 0;
    };
    // Somewhere that something to drive might stand, once the ground there is known.
    struct Candidate {
        int kind;
        Spot at;
        double yaw, asked;
    };
    // The handles of something that is drawn from blocks, while a player is near.
    struct Grip {
        ThingId first = 0;
        std::vector<Spot> at;
        ThingId of = 0;
    };
    struct Ball {
        ThingId id = 0;
        Spot at;
        double vx = 0, vy = 0, vz = 0, turn = 0, idle = 0;
    };

    void hear(const PlayNews& news, const PlayScene& scene, PlayOrders& orders);
    void hear(const PlayerEvent& event, const PlayScene& scene, PlayOrders& orders);
    void clicked_thing(const PlayerEvent& event, const PlayScene& scene, PlayOrders& orders);
    void command(const PlayerEvent& event, const PlayScene& scene, PlayOrders& orders);
    void buy(const PlayerEvent& event, const Deal& deal, PlayOrders& orders);
    void speak(const Somebody& who, const std::string& player, const PlayScene& scene, PlayOrders& orders);
    void get_into(const std::string& player, Machine& machine, const PlayScene& scene, PlayOrders& orders);
    void get_out(const std::string& player, const PlayScene& scene, PlayOrders& orders);
    void someone_left(const std::string& player, const PlayScene& scene, PlayOrders& orders);
    void run_machines(double seconds, const PlayScene& scene, PlayOrders& orders);
    void draw(Machine& machine, PlayOrders& orders);
    void remove(Machine& machine, PlayOrders& orders);
    void offer_machines(const PlayScene& scene, PlayOrders& orders);
    void run_grips(const PlayScene& scene, PlayOrders& orders);
    void run_ball(double seconds, const PlayScene& scene, PlayOrders& orders);
    void look_about(const PlayScene& scene, PlayOrders& orders);
    void exchange(Exchange what, std::function<void(bool, PlayOrders&)> then, PlayOrders& orders);
    std::vector<Body> others_near(const Spot& at, ThingId except, const PlayScene& scene) const;
    Machine* machine(ThingId id);
    void say(const std::string& player, Where where, std::string text, PlayOrders& orders) const { orders.words.push_back({player, where, std::move(text)}); }
    void guide(const std::string& player, const PlayScene& scene, PlayOrders& orders);
    const std::vector<KnownPlace>& places(const Spot& at);  // nearest first; good until the next call

    const Network& network_;
    const Fleet& fleet_;
    Rng rng_;
    std::vector<Step> slow_steps_;
    Ledger ledger_;
    Seats seats_;
    Terrain terrain_;
    Lifts lifts_;
    Taxis taxis_;
    Work work_;
    std::vector<Machine> machines_;
    std::vector<Body> bodies_;
    std::map<ThingId, Grip> grips_;                 // by what they belong to
    std::map<std::string, Keys> keys_;
    std::map<std::uint32_t, Deal> deals_;           // by menu
    std::map<ThingId, std::pair<ThingId, std::string>> passengers_;  // seat of one who is driven for pay: machine and skin
    std::deque<std::function<void(bool, PlayOrders&)>> after_exchange_, after_exchange_sent_;
    std::map<std::string, double> spoke_, absent_;
    std::vector<Candidate> candidates_;
    std::vector<std::pair<std::string, Somebody>> talk_next_;
    std::map<RegionKey, std::vector<KnownPlace>> places_;
    std::vector<KnownPlace> sorted_;
    std::vector<Boarding> boardings_;
    std::map<std::string, Ball> balls_;
    PlayOrders sent_;
    std::uint32_t menus_ = 0;
    double before_ = -1, offer_again_ = 0, look_again_ = 0;
    double hour_ = 12;
    bool raining_ = false;
    std::uint16_t seat_model_, ball_model_;
};

}  // namespace play
