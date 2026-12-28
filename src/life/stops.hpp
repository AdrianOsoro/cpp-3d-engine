// Places where public transport stops, and the people who wait there, get on, get off and walk away.
#pragma once

#include <string>
#include <vector>

#include "life/cast.hpp"
#include "life/orders.hpp"
#include "life/part.hpp"

namespace transit {

// A strip of pavement, platform or pier along which a vehicle's doors open. Heights are where feet are.
struct StopPlace {
    std::string name;
    Spot from, to;             // the edge of the strip, clear of the vehicle
    double away_x, away_z;     // unit vector from the vehicle into the strip
    double depth = 2;          // how far back people stand
    int busy = 6;              // people who wait there when it is busiest
    std::vector<Spot> way_out{};  // where people walk to from the middle of the strip; empty: they take the pavement
    double ceiling = 1e9;      // viewers above this see nothing of it

    Spot at(double along, double back) const;  // from 0 to 1 along the edge
};

// A vehicle that stands at a stop with its doors open.
struct Berth {
    int stop;                  // as returned by Stops::add
    std::vector<Spot> doors;   // just outside each
    double since, left;        // seconds the doors have been open, and still will be
    std::uint64_t vehicle;     // tells one vehicle from another
};

// How much is going on at an hour of the day, from 0 to 1: two rush hours, quiet nights.
double rush(double hour);

class Stops {
public:
    explicit Stops(std::uint64_t seed) : rng_(stream_seed(seed, "stops")) {}

    int add(StopPlace place);
    const StopPlace& place(int stop) const { return stops_[static_cast<std::size_t>(stop)].place; }
    std::size_t size() const { return stops_.size(); }
    void step(Scene& scene, const std::vector<Berth>& berths);

    int people() const { return static_cast<int>(people_.size()); }
    int waiting_at(int stop) const;
    long boarded() const { return boarded_; }
    long left() const { return left_; }

    struct Person {
        ThingId id;
        int stop;
        enum class Does : std::uint8_t { waits, boards, leaves, walks_off } does;
        Being who;
        double pace;
        Spot at;
        float yaw;
        std::vector<Spot> way;    // still to go
        double rest = 0;          // seconds before it sets off, or fidgets
        std::uint64_t vehicle = 0;
    };
    const std::vector<Person>& everyone() const { return people_; }

private:
    struct Stop {
        StopPlace place;
        double again = 0;
        std::uint64_t served = 0;  // the vehicle whose passengers have been dealt with
        double served_since = 0;
    };
    void fill(Scene& scene, std::size_t stop);
    void serve(Scene& scene, const Berth& berth);
    void walk_off(const Scene& scene, Person& person);
    bool move(Scene& scene, Person& person);

    Rng rng_;
    std::vector<Stop> stops_;
    std::vector<Person> people_;
    long boarded_ = 0, left_ = 0;
};

}  // namespace transit
