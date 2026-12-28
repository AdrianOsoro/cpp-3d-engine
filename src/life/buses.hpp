// City buses on their lines and coaches between the cities. They drive in the ordinary traffic; this part puts them on
// the road where the timetable says they are, tells them which way to go, and opens their doors at the stops.
#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "life/guided.hpp"
#include "life/part.hpp"
#include "life/stops.hpp"
#include "metro/bus_stops.hpp"

namespace transit {

class Buses {
public:
    explicit Buses(std::uint64_t seed) : seed_(stream_seed(seed, "buses")) {}

    void step(Scene& scene, Stops& stops, std::vector<Berth>& berths);

    std::optional<std::uint64_t> find(const Scene& scene, ThingId thing) const;
    std::optional<std::uint64_t> open_door_near(const Spot& at, double reach) const;
    std::optional<Carriage> carriage(std::uint64_t key) const;
    std::string summary() const;
    static bool owns(std::uint64_t key) { return key >= kFirstKey; }

    // One stop on a line, as the traffic sees it.
    struct Call {
        int stop;             // of Stops
        int lane;
        double front;         // where the bus's front bumper stands
        double due;           // seconds into its round when it leaves
        double run;           // seconds that it takes from the stop before
    };
    struct Line {
        int number;
        std::string colour;
        std::vector<Call> calls;
        std::vector<int> turns;   // every turn of the round, in order
        std::vector<int> lanes;   // and every lane between them, beginning with that of the first call
        double round = 0;         // seconds
        int buses = 0;            // when it is busiest
        double offset = 0;
    };
    struct Bus {
        ThingId id;
        std::size_t line;
        int number;               // which of the line's
        std::size_t next;         // call
        double stands = -1;       // seconds at the stop, -1 while it drives
        double late = 0;          // seconds behind its timetable when it left the last stop
        ThingId doors = 0, badge = 0;
        bool open = false;
        double due = 0;           // when it leaves the next stop, by the world's clock
        Carriage body{};
        Spot badge_at{};
    };
    struct Coach {
        ThingId id;
        std::set<int> served;     // stops it has been to
        int stop = -1;            // the one it stands at or makes for
        double stands = -1;
        ThingId doors = 0;
        bool open = false;
        Carriage body{};
    };
    const std::vector<Line>& lines() const { return lines_; }
    const std::vector<Bus>& buses() const { return buses_; }
    const std::vector<Coach>& coaches() const { return coaches_; }

    static constexpr double kDwell = 9;
    static constexpr std::uint64_t kFirstKey = std::uint64_t{1} << 40;

private:
    struct CoachStop {
        int stop, lane;
        double front;
    };
    void explore(Scene& scene, Stops& stops);
    std::optional<Line> trace(const Scene& scene, const metro::BusLine& plan, const metro::BusPlan& all, const std::vector<int>& ids);
    void send_out(Scene& scene, std::size_t line);
    void run_bus(Scene& scene, Bus& bus, const Stops& stops, std::vector<Berth>& berths);
    void run_coaches(Scene& scene, const Stops& stops, std::vector<Berth>& berths);
    void doors(Scene& scene, ThingId& doors, bool open, std::string_view look, const Body& body);

    std::uint64_t seed_;
    std::set<RegionKey> seen_;
    std::vector<Line> lines_;
    std::vector<Bus> buses_;
    std::vector<Coach> coaches_;
    std::vector<CoachStop> coach_stops_;
    std::map<std::pair<std::size_t, int>, double> again_;  // when a bus may be put on the road once more
};

}  // namespace transit
