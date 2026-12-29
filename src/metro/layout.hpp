// Where everything in a modern city lies: streets, lanes, pavements, crossings, blocks and parking bays, as plain
// numbers that depend only on the site and the seed. The generator builds from these, and the traffic program drives by
// them, so neither needs to look at blocks.
#pragma once

#include <array>
#include <cstdint>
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
inline constexpr int kLobby = 6, kStorey = 4;                   // heights of floors in towers and flats

// A street's middle line runs the whole way at x = line or z = line; both ends included.
struct StreetLine {
    int line;       // from the region's corner
    int from, to;   // how far it runs
    bool boulevard;
    int road() const { return boulevard ? kBoulevard : kRoad; }
    int kerb() const { return boulevard ? kBoulevardKerb : kKerb; }
};
// The same seven lines run north-south and east-west.
const std::array<StreetLine, 7>& street_lines();

// The street that a point lies on or beside, if any. `across` is measured across the street, `along` along it.
struct StreetHere {
    int off = 1000;  // signed distance from the middle line
    bool boulevard = false;
    bool on_road() const { return off >= -(boulevard ? kBoulevard : kRoad) && off <= (boulevard ? kBoulevard : kRoad); }
    bool on_street() const { return off >= -(boulevard ? kBoulevardKerb : kKerb) && off <= (boulevard ? kBoulevardKerb : kKerb); }
};
StreetHere street_at(int across, int along);

// Everything below is in world coordinates; y is the height of the surface that wheels or feet stand on.
struct Lane {
    double x0, z0, x1, z1;  // middle of the lane, in the direction of travel
    Dir heading;
    double y;
    double width;
    bool boulevard;
};
std::vector<Lane> lanes(const CitySite& site);  // on the side that kDriveOnLeft says

struct Pavement {
    double x0, z0, x1, z1;  // a line kept free of lamps, trees and bins
    double y;
};
std::vector<Pavement> pavements(const CitySite& site);

// Where two streets cross. Traffic stops `half + 4` from the middle; the zebra lies between 1 and 3 beyond the road's edge.
struct Crossing {
    double x, z, y;
    int half_x, half_z;  // half of the north-south street's roadway, and of the east-west one's
};
std::vector<Crossing> crossings(const CitySite& site);

enum class BlockUse : std::uint8_t {
    plaza, towers, flats, houses, park, school, mall, car_park, hospital, emergency, supermarket, fuel, hotel, library,
    station, construction, industry, worship, stadium,
    // On the outskirts:
    allotments, pitches, cottages, wood, paddock, orchard, pond, solar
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
    int i, k;  // column and row; -1 and 6 are the outskirts
    BlockUse use;
    Plot plot;
    std::uint64_t seed;  // for everything decided inside it
};
// Every block of the city, then those of the outskirts. Each city has at least one school, shopping centre, hospital,
// fire and police station, supermarket, station and fuel station.
// `seed` is Atlas::seed(), which differs from the number the atlas was made with.
std::vector<CityBlock> city_blocks(const CitySite& site, std::uint64_t seed);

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
// `seed` is Atlas::seed() here too.
std::vector<ParkingBay> parking_bays(const CitySite& site, std::uint64_t seed);

// Shared by the generator and the bays above.
inline constexpr int kMarketFront = 24;  // where a supermarket's front wall stands
inline constexpr int kDeck = 6;          // from one level of the multi-storey car park to the next
inline constexpr int kDecks = 3;

}  // namespace metro
