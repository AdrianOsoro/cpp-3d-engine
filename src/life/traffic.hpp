// Vehicles on the lanes: how fast they go, when they wait, and where every part of them is.
#pragma once

#include <deque>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "core/noise.hpp"
#include "life/network.hpp"

// Something on or near a road that is not a vehicle: a person, an animal, a player.
struct Obstacle {
    Spot at;
    double moves = 0;      // it may be so much nearer to a vehicle's path in the next moment
    bool crosses = false;  // somebody on a crossing: here it matters where all of the vehicle's body goes
    double along_x = 1, along_z = 0;  // where they face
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
    double for_people = 0;         // seconds it has stood for nothing but people in its way
    double eagerness = 1;          // of its driver: a factor on the speed limit
    double aside = 0;              // of its lane's middle, towards the kerb
    bool urgent = false, held = false;  // see set_urgent and hold
    bool gives_way = false;        // it has pulled over, or is about to, for an urgent one
    std::optional<Spot> goal;
    // Only for a tram:
    std::size_t next_stop = 0;     // of the lane it is on
    double stood = 0;              // seconds at that stop
    bool backwards = false;        // it has turned back: what was its rear is in front now
};

// A box on the ground, for drawing a vehicle and for checking that no two touch.
struct Body {
    Spot middle;  // on the ground
    double along_x = 0, along_z = 1;
    double pitch = 0;  // degrees, positive when facing down
    double length = 0, width = 0;
};
bool touch(const Body& a, const Body& b, double margin = 0);
// The next step of somebody who is in the way of a tram, or nothing if they are not. `onwards`: they may still finish their way
// over the track before it, else they go to the nearer side.
std::optional<Spot> step_aside(const Body& tram, const Pose& somebody, bool onwards, double step);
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

    bool is_tram(const Vehicle& v) const { return lane(v.lanes.back()).way == Way::tram; }
private:
    struct Taken {
        double front, rear;
        std::size_t vehicle;
        double not_before = -1e9;  // on a track beside this lane: only from here on do they come together
    };
    // A tram that has a crossing to itself, or stands before one and only waits for those who are still on it.
    struct Grant {
        ThingId tram;
        std::vector<int> turns;  // that must stay clear
    };
    struct Ahead {
        int key;
        double from, to;         // from the tram's front
        std::vector<const TrackCrossing*> parts;
    };
    std::vector<Ahead> crossings_ahead(const Vehicle& v) const;
    double way_for_a_tram(Vehicle& v, std::size_t self, double time, double horizon);
    bool is_clear_for_a_tram(const Ahead& crossing, const std::vector<int>& turns) const;
    std::vector<std::pair<int, double>> route_ahead(const Vehicle& v) const;
    double before_walkers(const Vehicle& v, double away) const;
    bool take_crossings(Vehicle& v, std::size_t self, std::span<const Ahead> crossings, double time);
    void leave_crossings(const Vehicle& v);
    bool tram_comes(int key, int turn, const Vehicle& v) const;
    double clear_of_tracks(const Vehicle& v) const;
    bool another_goes_before(const Vehicle& tram) const;
    double way_to_stop(Vehicle& v, double seconds);
    bool platform_is_free(int lane_id, ThingId except) const;
    void turn_back(Vehicle& v);
    const VehicleKind& kind(const Vehicle& v) const { return fleet_.kinds[static_cast<std::size_t>(v.kind)]; }
    const Lane& lane(int id) const { return network_.lanes()[static_cast<std::size_t>(id)]; }
    Pose behind(const Vehicle& v, double distance) const;
    void index_lanes();
    int choose_turn(const Vehicle& v);
    bool try_to_cross(Vehicle& v, double time);
    double free_way(const Vehicle& v, std::size_t self, double horizon) const;
    double clear_of_obstacles(const Vehicle& v, double horizon) const;
    double clear_of_people_crossing(const Vehicle& v, double horizon) const;
    bool is_clear_of_people(const Vehicle& v) const;
    double clear_ahead(const Vehicle& v, std::size_t self, double horizon) const;
    bool comes_out_beside(int turn, const Vehicle& urgent) const;
    void make_way();
    void steer_aside(std::size_t index, double seconds);
    void drive(std::size_t index, double time, double seconds);

    const Network& network_;
    const Fleet& fleet_;
    Rng rng_;
    std::vector<Vehicle> vehicles_;
    std::map<int, std::vector<Taken>> on_lane_;           // sorted from back to front
    std::map<int, std::vector<ThingId>> crossing_;        // by junction
    std::map<int, std::vector<Grant>> granted_, asking_;  // by TrackCrossing::key
    std::map<std::pair<int, int>, std::vector<Obstacle>> obstacles_;
    mutable std::map<std::tuple<int, int, bool>, bool> conflicts_;
    struct Closure {
        int lane;
        double from, to;
    };
    std::map<int, Closure> closures_;
    int next_closure_ = 1;
};
