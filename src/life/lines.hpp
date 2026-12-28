// Lines of public transport as plain data: what runs where and when. Anything that has a list of track points and stops
// can be made into one; the makers below do so for railways, undergrounds, trams, ferries and aircraft.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "life/course.hpp"
#include "life/stops.hpp"
#include "life/transit_models.hpp"

namespace transit {

enum class LineKind : std::uint8_t { metro, tram, train, ferry, river_boat, aircraft };

struct Run {
    std::size_t duty;
    double offset;             // seconds that it is ahead of the clock
    std::size_t consist;
    bool carries_people = true;
};

struct GuidedLine {
    std::string name;
    LineKind kind;
    Motion motion;             // what its duties were made with
    std::vector<StopPlace> stops;
    std::vector<Duty> duties;
    std::vector<Consist> consists;
    std::vector<Run> runs;
    bool hidden_ends = false;  // between two trips it is out of sight, in a tunnel or beyond the horizon
    double ceiling = 1e9;      // viewers above this see nothing of it
    std::vector<bool> cars_wait{};  // by stop: cars beside it wait while the doors are open
    int tracks = 0;            // lines with the same number, other than 0, keep clear of each other's vehicles

    struct Bounds {
        double x0, z0, x1, z1;
    };
    Bounds bounds() const;
};

// ---- Railways ----

// One terminus, in blocks along the railway from that end of its line. Offsets count to the right, seen along the line
// from its first point; `platform` is 1 if the platform of that track is on the right in the same sense, else -1.
struct Terminus {
    std::string name;
    double platform_from, platform_to;  // people wait between these
    double throat_from, throat_to;      // where the tracks cross over to the main ones
    double platform_height;             // of the feet on it, above the ballast
    double platform_edge = 3;           // from the track's middle
    double way_out;                     // along the line, where the platform's way out is
    // The track that an arriving train stands on until it leaves again.
    double track;
    int platform;
};
// A stop on the way, with a platform outside each of the two main tracks.
struct WayStop {
    std::string name;
    double from, to;           // blocks along the line
    double platform_height, platform_edge;
};
struct RailPlan {
    std::string name;
    std::vector<Spot> middle;  // between the two main tracks, at the height of the ballast's top, about a block apart
    double main_track;         // from the middle to each main track; trains keep to the side that cars do
    Terminus first, last;
    double top_speed = 20;
    std::vector<WayStop> on_the_way{};
};
GuidedLine make_railway(const Fleet& fleet, const RailPlan& plan, std::uint64_t seed);

// ---- Underground lines that run through from one end to the other, both ways ----

struct ThroughPlan {
    std::string name;
    std::vector<Spot> middle;
    double track;              // from the middle to each track; they keep to the side that cars do
    std::vector<double> stops; // along the middle
    std::vector<std::string> stop_names;
    double platform_half;      // half its length
    double platform_height;
    double platform_edge;      // from the track's middle, away from the other track
    double platform_depth = 3;
    double top_speed = 14;
    double headway = 60;       // seconds between two of them
    int cars = 3;
    double ceiling = 1e9;
};
GuidedLine make_through_line(const Fleet& fleet, const ThroughPlan& plan, std::uint64_t seed);

// ---- Trams, on two tracks in the middle of the street ----

struct TramStop {
    std::string name;
    double at;                 // of its middle, along the line
    double kerb;               // from the track's middle to where people wait; on both sides, each for its own direction
    double depth = 1.5;        // how far back they stand
    double half = 6;           // half the length of the strip
    bool cars_wait = true;     // there is a lane between the tram and the kerb, so cars stop while the doors are open
};
struct TramPlan {
    std::string name;
    int route = 0;             // shown at both ends; one of kTramRoutes, or 0
    TramType type = TramType::modern;
    std::vector<Spot> middle;  // between the tracks, at the height of the rails, a block or so apart
    double track;              // from there to each track
    std::vector<TramStop> stops;
    // At each end a tram stands on the track it came by, and changes to the other one within this many blocks.
    double crossover = 30;
    double top_speed = 10;
    double headway = 80;       // seconds between two of them
    int tracks = 1;            // see GuidedLine; the same for all routes that share rails
};
GuidedLine make_tram_line(const Fleet& fleet, const TramPlan& plan, std::uint64_t seed);

// ---- On the water ----

struct Pier {
    std::string name;
    Spot berth;                // the middle of the ship when it lies there, on the water's surface
    double along_x, along_z;   // which way its bow points then
    StopPlace place;
};
// `way` leads over open water from near the first pier to near the second, both ends included.
std::optional<GuidedLine> make_ferry(const Fleet& fleet, const std::string& name, const Pier& a, const Pier& b, const std::vector<Spot>& way, bool river, std::uint64_t seed);

// ---- In the air ----

struct Airstrip {
    std::string name;
    Spot start, end;           // of the runway's middle line; aircraft take off from the first towards the second, and land the same way
    Spot stand;                // the middle of the parked aircraft
    double nose_x, nose_z;     // where its nose points
    std::vector<Spot> taxi_out, taxi_in;  // from behind the stand to the runway's start; from its end to the stand
    StopPlace place;           // where people get on
    enum class Size : std::uint8_t { airliner, light, glider, sea } size = Size::light;
};
// Heights that an aircraft must stay above, such as hills and towers.
using Obstruction = std::function<double(double x, double z)>;
std::optional<GuidedLine> make_circuit(const Fleet& fleet, const Airstrip& strip, const Obstruction& highest, std::uint64_t seed);

// Straight up from a pad, round past some places, and back down.
struct Pad {
    std::string name;
    Spot at;
    StopPlace place;
};
std::optional<GuidedLine> make_helicopter_tour(const Fleet& fleet, const Pad& pad, const std::vector<Spot>& past, const Obstruction& highest, std::uint64_t seed);
std::optional<GuidedLine> make_balloon_flight(const Fleet& fleet, const Pad& pad, const Obstruction& highest, std::uint64_t seed);

}  // namespace transit
