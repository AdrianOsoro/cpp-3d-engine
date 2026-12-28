// Where everything in a modern city lies: streets, lanes, pavements, crossings, blocks and parking bays, as plain
// numbers that depend only on the atlas. The generator builds from these, and the traffic program drives by
// them, so neither needs to look at blocks.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"

namespace metro {

inline constexpr int kBlock = 64;    // from one street to the next
inline constexpr int kFirst = 64, kLast = 448;  // the outermost streets, counted from the region's corner
inline constexpr int kMiddle = 256;  // the boulevard, where the freeways cross
inline constexpr int kBlocks = 6;    // city blocks each way
inline constexpr int kRoad = 3, kKerb = 6;                      // half of a street's roadway, and with its pavements
inline constexpr int kBoulevard = 12, kBoulevardKerb = 15;      // the same for the boulevard
// Lanes beside a street's middle line, on the side that traffic keeps to (kDriveOnLeft in country/atlas.hpp); walkers keep to the middle row of the pavement.
inline constexpr double kLaneOfStreet = 2, kLanesOfBoulevard[]{4, 8};
// Whether the post at a crossing's corner, east or west and south or north of its middle (1 or -1), faces the traffic of
// the north-south street: posts stand on the near side, by the kerb.
constexpr bool faces_north_south(int east, int south) { return east * south == kKerbSide; }
constexpr double walking_line(bool boulevard) { return (boulevard ? kBoulevardKerb : kKerb) - 1; }
inline constexpr int kLobby = 6, kStorey = 4;                   // heights of floors in towers and flats

// Which streets go on outside the city, by side and by street (0 to 6, from the west or from the north). The others end
// in a T-junction on the outermost street of that side.
struct CityExits {
    std::array<std::array<bool, kBlocks + 1>, 4> on{};
    bool& at(Dir side, int street) { return on[static_cast<std::size_t>(side)][static_cast<std::size_t>(street)]; }
    bool at(Dir side, int street) const { return on[static_cast<std::size_t>(side)][static_cast<std::size_t>(street)]; }
};
CityExits city_exits(const Atlas& atlas, const CitySite& site);

// A street's middle line lies at x = line or z = line, counted from the region's corner, and its roadway covers the
// blocks `from` to `to` along it, both included: up to the region's edge, or across the outermost street it ends on.
struct StreetLine {
    int line;
    int from, to;
    bool boulevard;
    int road() const { return boulevard ? kBoulevard : kRoad; }
    int kerb() const { return boulevard ? kBoulevardKerb : kKerb; }
    bool enters() const { return from == 0; }               // goes on beyond the north or west edge
    bool leaves() const { return to == region_size - 1; }   // and beyond the south or east edge
};

// The street that a point lies on or beside, if any.
struct StreetHere {
    int off = 1000;  // signed distance from the middle line
    bool boulevard = false;
    bool on_road() const { return off >= -(boulevard ? kBoulevard : kRoad) && off <= (boulevard ? kBoulevard : kRoad); }
    bool on_street() const { return off >= -(boulevard ? kBoulevardKerb : kKerb) && off <= (boulevard ? kBoulevardKerb : kKerb); }
};

// What lies between two neighbouring crossings, or between the last one and the city's edge. "Onwards" is south or east.
enum class Piece : std::uint8_t {
    none,       // no street: two blocks are joined into one, or the street ends on the outermost one
    street, one_way_onwards, one_way_back,
    bend_low,   // only the mouth at the crossing before it: a bending avenue leaves here
    bend_high   // and only the one at the crossing after it
};
constexpr bool is_one_way(Piece p) { return p == Piece::one_way_onwards || p == Piece::one_way_back; }

inline constexpr int kMouth = 5;                       // how far an avenue runs straight before it bends
inline constexpr double kRing = 9.5, kIsland = 3.5;      // a roundabout's outer edge and its island
inline constexpr double kRingLane = (kRing + kIsland) / 2;
inline constexpr double kRingPavement = 12.5;
inline constexpr double kOneWayLane = 1;               // from the middle to the only lane; cars park on its far side

// A street that swings from one street's line to the next one's, across a block that is a park.
struct Avenue {
    int west, row;     // the block it crosses
    bool falls_east;   // its northern end is on the western line
};

// The streets of one city; everything else here is worked out from it.
struct StreetPlan {
    CitySite site;
    std::uint64_t seed;  // Atlas::seed()
    CityExits exits;
    std::array<StreetLine, kBlocks + 1> north_south, east_west;
    // By street, then along it: number 0 lies before the first crossing, 7 after the last.
    using Pieces = std::array<std::array<Piece, kBlocks + 2>, kBlocks + 1>;
    Pieces north_south_pieces{}, east_west_pieces{};
    std::array<std::array<bool, kBlocks + 1>, kBlocks + 1> roundabouts{};  // by column, then row, of the crossing
    std::optional<Avenue> avenue{};
    // Counted from the region's corner.
    StreetHere north_south_at(int x, int z) const { return on(north_south, north_south_pieces, x, z); }
    StreetHere east_west_at(int x, int z) const { return on(east_west, east_west_pieces, z, x); }
    std::array<bool, 4> arms(int column, int row) const;  // by Dir, whether a street leads that way from a crossing

private:
    static StreetHere on(const std::array<StreetLine, kBlocks + 1>& streets, const Pieces& pieces, int across, int along);
};
StreetPlan street_plan(const CitySite& site, std::uint64_t seed, const CityExits& exits);
StreetPlan street_plan(const Atlas& atlas, const CitySite& site);

// Everything below is in world coordinates; y is the height of the surface that wheels or feet stand on.
struct StreetPoint {
    double x, z;
};

// A piece of street from one crossing to the next, or to the city's edge. All driving can be worked out from these: join
// what meets at each crossing.
struct Run {
    std::vector<StreetPoint> middle;  // from the edge of one crossing's roadway to the edge of the next one's
    Piece piece;                // street, or one way along `middle` or against it
    bool boulevard;
    int from = -1, to = -1;     // an index into crossings(); -1 at the city's edge
    Dir leaves, arrives;        // the side of the crossing it starts at, and of the one it ends at
};
std::vector<Run> runs(const StreetPlan& plan);

struct Lane {
    std::vector<StreetPoint> path;  // the middle of the lane, in the direction of travel
    double y;
    double width;
    bool boulevard;
    int run;       // an index into runs()
    bool onwards;  // drives along the run rather than against it
};
std::vector<Lane> lanes(const StreetPlan& plan);

// Where a street reaches the city's edge. Outside, a road takes it up with the same middle, height and width.
struct Exit {
    double x, z, y;  // on the edge itself, in the middle of the roadway; y is the surface that wheels run on
    Dir out;         // the way that leads out of the city
    int line;        // which street, as in StreetLine
    bool boulevard;
    int half_road, half_kerb;  // blocks to either side of the middle one: the roadway, and with its pavements
    double road_width() const { return 2 * half_road + 1; }
    double full_width() const { return 2 * half_kerb + 1; }
};
std::vector<Exit> exits(const StreetPlan& plan);

struct Pavement {
    double x0, z0, x1, z1;  // a line kept free of lamps, trees and bins
    double y;
};
std::vector<Pavement> pavements(const StreetPlan& plan);

// Where streets meet. Traffic stops `half + 4` from the middle; the zebra lies between 1 and 3 beyond the road's edge. At a
// roundabout both are counted from its outer edge, kRing from the middle. Where only two
// arms meet, a street passes through or turns, and there is neither.
enum class Meeting : std::uint8_t { passes_through, signals, roundabout };
struct Crossing {
    double x, z, y;
    int half_x, half_z;        // half of the north-south street's roadway, and of the east-west one's
    std::array<bool, 4> arms;  // by Dir, whether a street leads that way; three make a T-junction
    Meeting kind;
};
// By column, then row: number 7 * column + row.
std::vector<Crossing> crossings(const StreetPlan& plan);

enum class BlockUse : std::uint8_t {
    plaza, towers, flats, houses, park, school, mall, car_park, hospital, emergency, supermarket, fuel, hotel, library,
    station, construction, industry, worship, stadium,
    // On the outskirts:
    allotments, pitches, cottages, wood, paddock, orchard, pond, solar,
    // Where the streets make room: a park that an avenue runs through, and a court between two joined blocks:
    green, court
};
std::string_view name_of(BlockUse use);

// A rectangle seen from the street it faces: u runs left to right along that street, v away from it.
struct Plot {
    int x0, z0, x1, z1;  // world coordinates, both ends included
    Dir front;
    int width() const { return front == Dir::north || front == Dir::south ? x1 - x0 + 1 : z1 - z0 + 1; }
    int depth() const { return front == Dir::north || front == Dir::south ? z1 - z0 + 1 : x1 - x0 + 1; }
    int x(int u, int v) const;
    int z(int u, int v) const;
    // A smaller rectangle inside, given in this plot's own coordinates; `turned` counts quarter turns of its front.
    Plot part(int u0, int v0, int u1, int v1, int turned = 0) const;
};

struct CityBlock {
    int i, k;  // column and row; -1 and 6 are the outskirts. A court has those of the block west or north of it.
    BlockUse use;
    Plot plot;
    std::uint64_t seed;  // for everything decided inside it
};
// Every block of the city, then those of the outskirts. Each city has at least one school, shopping centre, hospital,
// fire and police station, supermarket, station and fuel station.
std::vector<CityBlock> city_blocks(const StreetPlan& plan);

// The plots of a block of houses, each with its own front.
struct HousePlot {
    Plot plot;
    bool mirrored;  // the drive is on the right instead of the left
    std::uint64_t seed;
};
std::vector<HousePlot> house_plots(const CityBlock& block);

enum class BayKind : std::uint8_t { car, bus, lorry, ambulance, fire_engine, police, pump };
struct ParkingBay {
    double x, y, z;  // the middle of the bay
    Dir heading;     // where the nose points when parked
    BayKind kind;
    int length, width;
};
std::vector<ParkingBay> bays_of(const CityBlock& block, int ground);
std::vector<ParkingBay> kerb_bays(const StreetPlan& plan);     // along the one-way streets
std::vector<ParkingBay> parking_bays(const StreetPlan& plan);

// Shared by the generator and the bays above.
inline constexpr int kMarketFront = 24;  // where a supermarket's front wall stands
inline constexpr int kDeck = 6;          // from one level of the multi-storey car park to the next
inline constexpr int kDecks = 3;

}  // namespace metro
