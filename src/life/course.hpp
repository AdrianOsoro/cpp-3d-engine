// Movement along a fixed line: trains, trams, metros, ferries, aircraft, balloons. Where such a vehicle is follows from
// the time alone, so it keeps its timetable, never jumps, and needs no thought while nobody is near.
#pragma once

#include <cstddef>
#include <vector>

#include "life/orders.hpp"
#include "life/traffic.hpp"

namespace transit {

// A line through the air as well as over the ground; distances count along its slope.
struct Guide {
    std::vector<Spot> points;
    std::vector<double> travelled;

    void add(const Spot& p);
    double length() const { return travelled.empty() ? 0 : travelled.back(); }
    std::size_t index_at(double distance) const;
    Spot at(double distance) const;  // carries on straight beyond the ends
    // The horizontal turn for each block, positive to the left, taken over `reach` blocks.
    double bend_at(double distance, double reach) const;
};

// A stop on the way: at which distance, for how long, and which of the line's stops it is; -1 is none that people use.
struct TimedStop {
    double at;
    double seconds;
    int stop = -1;
};

struct Motion {
    double speed_up = 1.2, brake = 1.2;  // blocks/s^2
    double sideways = 1.6;               // how hard it may be pushed in a bend; lowers the speed there
};

// Where something is at one moment.
struct Moment {
    double at = 0;      // blocks along the guide
    double speed = 0;
    int stop = -1;      // while it stands at one
    bool stands = false;
    double since = 0, left = 0;  // seconds it has stood, and still will
};

// One journey from standing to standing. `limit` is the highest speed; it holds everywhere or, with one number for each
// point, differs along the way.
class Course {
public:
    Course(Guide guide, std::vector<double> limit, std::vector<TimedStop> halts, const Motion& motion);

    const Guide& guide() const { return guide_; }
    const std::vector<TimedStop>& halts() const { return halts_; }
    double seconds() const { return seconds_; }
    Moment at(double clock) const;  // before the start and after the end it stands there
    double arrives(std::size_t halt) const { return halt_begins_[halt]; }

private:
    struct Mark {
        double at, speed, clock;
    };
    Guide guide_;
    std::vector<TimedStop> halts_;
    std::vector<double> halt_begins_;
    std::vector<Mark> marks_;
    double seconds_ = 0;
};

// Several courses one after the other, again and again. The last halt of one is where the next begins.
struct Trip {
    Course course;
    // It moves tail first, as a train does on its way back and an aircraft that is pushed from its stand.
    bool backwards = false;
};

struct Duty {
    std::vector<Trip> trips;
    std::vector<double> starts;
    double cycle = 0;

    explicit Duty(std::vector<Trip> all);
    struct Now {
        std::size_t trip;
        Moment moment;
    };
    Now at(double clock) const;  // any clock; it starts over after each cycle
};

// Where a piece of the vehicle is: `ahead` of its middle, standing on two points `base` apart.
Body body_on(const Guide& guide, double at, bool backwards, double ahead, double base, double length, double width);

// Curves through the given places with bends no tighter than `radius` where there is room for them.
Guide round_off(const std::vector<Spot>& places, double radius, double step = 1);

}  // namespace transit
