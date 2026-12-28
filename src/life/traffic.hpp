// Vehicles on the lanes: how fast they go, when they wait, and where every part of them is.
#pragma once

#include <deque>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "core/noise.hpp"
#include "life/network.hpp"

// Something on or near a road that is not a vehicle: a person, an animal, a player.
struct Obstacle {
    Spot at;
};

// Which side of its lane a vehicle finds the kerb on: 1 to its right, -1 to its left where traffic keeps left. Every
// distance "aside" is measured towards the kerb, so nothing else here depends on it.
inline constexpr double kKerbSide = 1;

// A place beside the road, or on it, where a vehicle is told to stop: its front bumper, and how far from the lane's middle
// towards the kerb.
struct Halt {
    int lane = -1;
    double at = 0, aside = 0;
    double gap = 1.6;              // how close it comes to whoever stands in front of it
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
    double pace = 1;               // another one, for those that crawl along or are in a hurry
    bool urgent = false;           // blue lights: others make way, and red does not hold it
    std::deque<int> errand;        // turns it has been told to take
    std::optional<Halt> halt;
    bool standing = false;         // it has reached its halt
    // From its lane's middle towards the kerb: its front now, and where it steers to. The rest of it follows its front.
    double aside = 0, goal_aside = 0;
    double beside = 0;             // where it drives when nothing is in the way: a sweeper keeps to the gutter
    bool held = false;             // see hold
    bool gives_way = false;        // it has pulled over, or is about to, for an urgent one
    std::optional<Spot> goal;      // see send_to
    double driven = 0;
    std::deque<std::pair<double, double>> drift;  // where its front was, by distance driven; empty when it keeps to the lane
};

// Part of a lane that is closed. Traffic passes it on the lane beside it, by turns if that one runs the other way.
struct Closure {
    int id = 0;
    int lane = -1, other = -1;
    double from = 0, to = 0;       // what is closed, along `lane`
    double pass = 0;               // how far aside one drives to get by
    double zone[2][2]{};           // on each of the two lanes: where the single file begins and ends
    enum class State : std::uint8_t { clearing, shut, opening } state = State::clearing;
    std::vector<ThingId> inside;
    std::vector<ThingId> working;  // these belong there and take no notice
    int side = 0;                  // whose turn it is: 0 for `lane`, 1 for `other`
    double since = 0;
    double asked[2]{-1e9, -1e9};   // when someone last wanted to come in
};

// Everybody stops here for a moment.
struct Gate {
    int id = 0;
    int lane = -1;
    double at = 0, seconds = 0;
    std::vector<ThingId> passed;
    ThingId waits = 0;             // the one that stands there
    double waited = 0;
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

    // For parts. Vehicles are known by their id; those that are gone are ignored.
    const Vehicle* find(ThingId id) const;
    // Blue lights: it passes red signals and drives round the others, who pull over and stop.
    void set_urgent(ThingId id, bool urgent) { hurry(id, urgent, urgent ? 1.35 : 1); }
    // It brakes and stays where it is, or goes on. Those behind it wait.
    void hold(ThingId id, bool held);
    // At every junction it takes the turn that leads nearest to this place. Without a place it wanders again.
    void send_to(ThingId id, std::optional<Spot> place);
    // Nobody drives into this piece of a lane; those who are in it drive out. Returns what reopen() needs.
    int close_lane(int lane, double from, double to);
    void reopen(int closure);

    // More exactly, as public services need it.
    // Sends it to a halt by the shortest way; false if there is none.
    bool send(ThingId id, const Halt& halt);
    // It joins the traffic again, as soon as there is room.
    void let_go(ThingId id);
    void hurry(ThingId id, bool urgent, double pace);
    void keep_beside(ThingId id, double aside);
    // The room from a lane's middle towards the side, up to the kerb or the edge of the hard shoulder, for a vehicle this wide.
    double room_beside(int lane, double width) const;
    // Closes a part of a lane as soon as it is empty. `pass` is negative, away from the kerb. Nothing if it does not fit there.
    std::optional<int> close_lane(int lane, double from, double to, double pass, const std::vector<ThingId>& working);
    bool can_close(int lane, double from, double to, double pass) const { return plan_closure(lane, from, to, pass).has_value(); }
    void join_closure(int closure, ThingId vehicle);  // it belongs there, like those named at the start
    bool is_shut(int closure) const;
    void open_lane(int closure);   // gone once those inside have left
    std::optional<int> set_gate(int lane, double at, double seconds);
    void remove_gate(int gate);
    // Metres to drive from the start of each lane to a place on one, for this kind of vehicle.
    std::map<int, double> ways_to(int lane, double at, int kind) const;
    const std::vector<Closure>& closures() const { return closures_; }
    const std::vector<Gate>& gates() const { return gates_; }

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
    // The way ahead of an urgent vehicle, from a little behind its front.
    struct Rush {
        std::size_t vehicle;
        std::vector<Pose> way;
        std::vector<int> junctions, lanes;
    };
    struct Side {
        double left, right;
        bool overlaps(const Side& other) const { return right > other.left - 0.15 && other.right > left - 0.15; }
    };
    Vehicle* seek(ThingId id);
    std::optional<Pose> ahead(const Vehicle& v, double distance) const;
    std::optional<double> front_on(const Vehicle& v, int lane) const;
    double aside_at(const Vehicle& v, double distance) const;
    Side side_of(const Vehicle& v) const;
    bool allowed(const VehicleKind& kind, const Lane& turn) const;
    void look_out_for_urgent();
    bool makes_way(const Vehicle& v) const;
    bool may_return(const Vehicle& v) const;
    std::vector<Body> reach_of(const Vehicle& v, bool with_way) const;
    double probe(const Vehicle& v, double aside, double horizon, const std::vector<Body>& others) const;
    double steer_past(Vehicle& v, double horizon);
    double clear_of_urgent(const Vehicle& v, double horizon) const;
    double heed_closures(Vehicle& v, double time, double seconds, bool& passing);
    double heed_gates(Vehicle& v, double seconds);
    std::optional<Closure> plan_closure(int lane, double from, double to, double pass) const;
    void tidy_closures();
    void index_lanes();
    int choose_turn(Vehicle& v);
    bool try_to_cross(Vehicle& v, double time);
    double free_way(const Vehicle& v, std::size_t self, double horizon) const;
    double clear_of_obstacles(const Vehicle& v, double horizon) const;
    void drive(std::size_t index, double time, double seconds);

    const Network& network_;
    const Fleet& fleet_;
    Rng rng_;
    std::vector<Vehicle> vehicles_;
    std::vector<Rush> rushes_;
    std::vector<Closure> closures_;
    std::vector<Gate> gates_;
    int next_number_ = 1;
    struct Block {
        int lane;
        double from, to;
    };
    std::map<int, Block> blocks_;                         // by close_lane without a way past
    std::map<int, std::vector<Taken>> on_lane_;           // sorted from back to front
    std::map<int, std::vector<ThingId>> crossing_;        // by junction
    std::map<std::pair<int, int>, std::vector<Obstacle>> obstacles_;
    mutable std::map<std::tuple<int, int, bool>, bool> conflicts_;
};
