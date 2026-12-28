// Runs the vehicles of guided lines round the players: shows them, opens their doors, lets them wait for what is in their
// way, and closes level crossings in front of them.
#pragma once

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "life/lines.hpp"
#include "life/part.hpp"
#include "life/stops.hpp"

namespace transit {

// What a player inside a vehicle needs to know about it. Buses give the same.
struct Carriage {
    Spot at;                     // where its model stands
    double along_x = 0, along_z = 1;
    double pitch = 0;
    const std::vector<Spot>* seats = nullptr;
    int stop = -1;               // while its doors are open
    double since = 0, left = 0;  // seconds they have been open, and still will be
    double speed = 0;
    std::uint64_t vehicle = 0;   // the same for all pieces of one train
};

// Where a road crosses rails on the level.
struct RoadCrossing {
    Spot at;                 // the middle between the tracks, on the road
    double along_x, along_z; // the road's direction
    double half_road = 3.6;  // from the road's middle to where a barrier's post may stand
    double half_rails = 8;   // from the rails' middle to where vehicles stop
    // Where the arms turn, if posts with lights stand there already.
    struct Bar {
        Spot pivot;
        double across_x, across_z;  // unit vector over the lane
    };
    std::optional<std::array<Bar, 2>> bars{};
};

class Guided {
public:
    explicit Guided(const Fleet& fleet) : fleet_(fleet) {}

    void add_line(GuidedLine line, Stops& stops);
    void add_crossing(RoadCrossing crossing, std::size_t line);  // of a line that was added before
    void step(Scene& scene, const Stops& stops, std::vector<Berth>& berths);

    // What is heard in this step: tram bells, the horn before a crossing, doors. Whoever plays sounds may take these.
    struct Heard {
        std::string_view sound;    // of the game
        ThingId from;              // goes along with this thing
        Spot at;
        double volume, pitch;
    };
    const std::vector<Heard>& heard() const { return heard_; }

    // For players who get on: a vehicle by one of its things, or the nearest open door.
    std::optional<std::uint64_t> find(ThingId thing) const;
    std::optional<std::uint64_t> open_door_near(const Spot& at, double reach) const;
    std::optional<Carriage> carriage(std::uint64_t key) const;
    std::vector<std::uint64_t> all_carriages() const;  // those that can be seen
    // Someone rides in it: it is never taken away.
    void set_ridden(std::uint64_t key, bool ridden);

    const std::vector<GuidedLine>& lines() const { return lines_; }
    std::string summary() const;

    struct Moving {
        const GuidedLine* line;
        std::size_t run;
        Duty::Now now;
        double delay;
        std::vector<Body> cars;
    };
    std::vector<Moving> moving() const;  // everything near a player, for tests
    struct Gate {
        RoadCrossing crossing;
        std::size_t line;
        bool closed = false;
        double shut = 0;          // 0 the barriers are up, 1 they are down
        std::vector<int> closures;
        ThingId arms[2] = {}, posts[2] = {}, lamps[2] = {};
        bool blocked = false;     // something stands on the rails
    };
    const std::vector<Gate>& gates() const { return gates_; }

private:
    struct Shown {
        ThingId id = 0, doors = 0, rotor = 0, badge = 0;
        ThingId leaving = 0;      // the other form of an aircraft, removed one step after it was replaced
        bool sideways = false;
        double again = 0;         // when to try once more to show it
        Spot sent;                // what the server was last told
        float yaw = 0, pitch = 0;
        double lean = 0;
        Body body;
    };
    struct Vehicle {
        std::size_t line, run;
        double delay = 0, rate = 1;
        double speed = 0;
        bool near = false;
        int ridden = 0;
        int open_side = 0;        // 1 left, -1 right, 0 closed
        double open_since = 0, open_left = 0;
        Duty::Now now{0, {}};
        std::vector<int> closures;  // lanes in which cars wait for its passengers
        double bell = 0;          // not before this time once more
        std::vector<Shown> cars;
    };
    const Consist& consist(const Vehicle& v) const { return lines_[v.line].consists[lines_[v.line].runs[v.run].consist]; }
    const Course& course(const Vehicle& v) const { return lines_[v.line].duties[lines_[v.line].runs[v.run].duty].trips[v.now.trip].course; }
    bool backwards(const Vehicle& v) const { return lines_[v.line].duties[lines_[v.line].runs[v.run].duty].trips[v.now.trip].backwards; }
    Duty::Now when(const Vehicle& v, double time) const;
    Body body(const Vehicle& v, const Duty::Now& now, const Car& car) const;
    bool must_wait(const Scene& scene, const Vehicle& v) const;
    bool street_is_clear(const Scene& scene, const Vehicle& v, double front, double braking) const;
    void share_the_street(Scene& scene, Vehicle& v);
    void show(Scene& scene, Vehicle& v);
    void hide(Scene& scene, Shown& shown);
    void run_gates(Scene& scene);
    static int side_of_stop(const StopPlace& place, const Body& body);

    const Fleet& fleet_;
    std::vector<GuidedLine> lines_;
    std::vector<GuidedLine::Bounds> bounds_;
    std::vector<std::vector<int>> stop_ids_;  // of each line, as known to Stops
    std::vector<Vehicle> vehicles_;
    std::vector<Gate> gates_;
    std::vector<Heard> heard_;
    std::uint16_t arm_look_ = kNoLook, post_look_ = kNoLook, lamp_looks_[2] = {kNoLook, kNoLook};
};

}  // namespace transit
