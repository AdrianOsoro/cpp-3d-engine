// Tracks and trains that stand on them, at full size: a coach is 5 wide and people can walk through it.
//
// The game's own rail block is a cart track one block wide, a third of the width these trains need. Here each running
// rail is a line of slabs, two blocks apart, over timber sleepers in the ballast. Slabs also climb in half steps, need
// no support, and never change shape in the live game.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "country/props.hpp"

// Heights above the ballast's top block, for everything that has to fit a train.
inline constexpr int kTrainFloor = 2;     // the block people stand on inside; platforms are as high
inline constexpr int kTrainRoof = 6;      // the highest block of a coach
inline constexpr int kTrainHalf = 2;      // a train covers this many blocks on each side of its track's middle
inline constexpr int kPlatformEdge = 3;   // where a platform may begin
inline constexpr int kContactWire = 8;
inline constexpr int kTunnelRoof = 10;    // above the wire

// A straight track from u0 to u1 with its middle at v.
void lay_track(const Plot& plot, int u0, int u1, int v, const Mix& ballast, std::string_view sleeper = "spruce_planks");
// A buffer stop that faces a train coming from ahead.
void buffer_stop(const Plot& plot, int u, int v);

enum class TrainKind : std::uint8_t { steam, express, local, freight, metro };

// Every piece stands on the plot's ballast with its rear at u = 0 and its track's middle at v = 0.
struct Livery {
    std::string body, band, roof, seat, door;
};
Livery livery_of(TrainKind kind, std::uint64_t seed);

inline constexpr int kSteamEngine = 26;  // lengths, engine and tender together
inline constexpr int kCoach = 18;
inline constexpr int kExpressHead = 20;
inline constexpr int kExpressCar = 18;
inline constexpr int kDiesel = 17;
inline constexpr int kWagon = 13;
inline constexpr int kMetroCar = 15;

void steam_engine(const Plot& plot, std::string_view colour);
void coach(const Plot& plot, const Livery& livery);
void express_head(const Plot& plot, const Livery& livery);
void express_car(const Plot& plot, const Livery& livery);
void diesel(const Plot& plot, std::string_view colour);
enum class Wagon : std::uint8_t { containers, tank, coal, timber, van, cars };
void wagon(const Plot& plot, Wagon kind, std::uint64_t seed);
void metro_car(const Plot& plot, const Livery& livery, bool front, bool rear);

// How many blocks a train of this many coaches, cars or wagons takes, engines included.
int train_length(TrainKind kind, int cars);
// The engine is at the far end, ahead. Couplings and gangways join the pieces.
void standing_train(const Plot& plot, TrainKind kind, int cars, std::uint64_t seed);
