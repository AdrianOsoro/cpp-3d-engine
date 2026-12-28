// Vehicles on the lanes: how fast they go, when they wait, and where every part of them is.
#pragma once

#include <deque>
#include <map>
#include <optional>
#include <vector>

#include "core/noise.hpp"
#include "life/network.hpp"

// Something on or near a road that is not a vehicle: a person, an animal, a player.
struct Obstacle {
    Spot at;
};

// Where a vehicle goes when somebody has asked for it, instead of anywhere it likes.
struct Errand {
    std::map<int, int> turns;  // at the end of this lane, take that turn
    int last_lane = -1;        // where it stops, and stays until it is told to go on
    double stop_at = 0;        // along that lane
    bool hold = false;         // stop as soon as it can
};

struct Vehicle {
    ThingId id = 0;                // of its model; trailer and crew follow it
    int kind = 0;
    std::uint16_t look = 0, trailer_look = 0;
    std::vector<int> crew_types;   // which of Crew::types
    std::deque<int> lanes;         // those it stands on, the last one under its front
    double front = 0;              // how far along that lane
    double speed = 0;
    int next_turn = -1;            // chosen when it enters a lane
    bool may_cross = false;        // it has the junction ahead, or the one it is on
    double patience = 0;           // seconds it has stood still
    double eagerness = 1;          // of its driver: a factor on the speed limit
    std::optional<Errand> errand = std::nullopt;
    double aside = 0;              // to the right of its lane's middle
    bool urgent = false, held = false;  // see set_urgent and hold
    bool gives_way = false;        // it has pulled over, or is about to, for an urgent one
    std::optional<Spot> goal;
};

// A box on the ground, for drawing a vehicle and for checking that no two touch.
struct Body {
    Spot middle;  // on the ground
    double along_x = 0, along_z = 1;
    double pitch = 0;  // degrees, positive when facing down
    double length = 0, width = 0;
};
bool touch(const Body& a, const Body& b, double margin = 0);
float yaw_of(double along_x, double along_z);

struct Bodies {
    Body vehicle;
    std::optional<Body> trailer;
};

class Traffic {
public:
    Traffic(const Network& network, const Fleet& fleet, std::uint64_t seed);

    // Moves everything by one step. `time` runs the signals.
    void step(double time, double seconds, const std::vector<Obstacle>& obstacles);
    // Puts a vehicle on a lane if there is room; returns its index.
    std::optional<std::size_t> place(int lane, double front, int kind, ThingId id);
    void remove(std::size_t index);
    // Sends a vehicle on an errand, or lets it go its own way again. False if there is no such vehicle.
    bool send(ThingId id, std::optional<Errand> errand);

    // For parts. Vehicles are known by their id; those that are gone are ignored.
    const Vehicle* find(ThingId id) const;
    // Blue lights: it passes red signals and drives between the others, who pull over and stop. On dirt roads and in the
    // old town there is no room for that.
    void set_urgent(ThingId id, bool urgent);
    // It brakes and stays where it is, or goes on. Those behind it wait.
    void hold(ThingId id, bool held);
    // At every junction it takes the turn that leads nearest to this place. Without a place it wanders again.
    void send_to(ThingId id, std::optional<Spot> place);
    // Nobody drives into this piece of a lane; those who are in it drive out. Returns what reopen() needs.
    int close_lane(int lane, double from, double to);
    void reopen(int closure);

    const std::vector<Vehicle>& vehicles() const { return vehicles_; }
    Bodies bodies(const Vehicle& vehicle) const;
    // The way past a crossing's zebra is clear of vehicles that move.
    bool someone_drives_near(const Spot& at, double reach) const;

private:
    struct Taken {
        double front, rear;
        std::size_t vehicle;
    };
    const VehicleKind& kind(const Vehicle& v) const { return fleet_.kinds[static_cast<std::size_t>(v.kind)]; }
    const Lane& lane(int id) const { return network_.lanes()[static_cast<std::size_t>(id)]; }
    Pose behind(const Vehicle& v, double distance) const;
    void index_lanes();
    int choose_turn(const Vehicle& v);
    bool try_to_cross(Vehicle& v, double time);
    double free_way(const Vehicle& v, std::size_t self, double horizon) const;
    double clear_of_obstacles(const Vehicle& v, double horizon) const;
    double clear_ahead(const Vehicle& v, std::size_t self, double horizon) const;
    void make_way();
    void steer_aside(std::size_t index, double seconds);
    void drive(std::size_t index, double time, double seconds);

    const Network& network_;
    const Fleet& fleet_;
    Rng rng_;
    std::vector<Vehicle> vehicles_;
    std::map<int, std::vector<Taken>> on_lane_;           // sorted from back to front
    std::map<int, std::vector<ThingId>> crossing_;        // by junction
    std::map<std::pair<int, int>, std::vector<Obstacle>> obstacles_;
    mutable std::map<std::tuple<int, int, bool>, bool> conflicts_;
    struct Closure {
        int lane;
        double from, to;
    };
    std::map<int, Closure> closures_;
    int next_closure_ = 1;
};
