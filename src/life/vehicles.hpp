// Every vehicle: its size, how it drives, and what it is made of. Measures are in blocks, in proportion to a player of
// 1.8 blocks and lanes of 3.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "life/orders.hpp"

// Where a kind of vehicle is seen.
enum class Way : std::uint8_t { freeway, paved, dirt, street, boulevard, old_town, sea };
constexpr std::uint16_t only(Way way) { return static_cast<std::uint16_t>(1U << static_cast<unsigned>(way)); }

// A creature that belongs to the vehicle: its rider, or the horse that pulls it.
struct Crew {
    enum class Role : std::uint8_t { rider, walks_ahead };
    Role role;
    std::vector<std::string> types;    // one of these, "type|options"
    double ahead = 0, left = 0;        // from the vehicle's middle, for those that walk
};

struct VehicleKind {
    std::string name;
    double length, width, height;
    double wheelbase;                  // between the axles; both follow the lane
    double top_speed;                  // blocks a second
    double weight;                     // how common it is among the vehicles of its roads
    std::uint16_t ways;                // the roads it uses
    std::vector<std::uint16_t> looks;  // models, one for each colour
    double seat_y = 0, seat_z = 0;     // the model's own place within the vehicle; riders sit there
    std::vector<Crew> crew = {};
    // A trailer follows its hitch on a pivot of its own.
    std::vector<std::uint16_t> trailer_looks = {};
    double trailer_length = 0;
    double middle = 0;  // how far the whole vehicle's middle lies ahead of the model's own

    bool uses(Way way) const { return (ways & only(way)) != 0; }
    bool is_long() const { return length > 7; }  // cannot turn within an ordinary street
    double whole_length() const { return trailer_looks.empty() ? length : length + kHitchGap + trailer_length; }
    static constexpr double kHitchGap = 0.5;
};

// Which posts of a crossing show what. The metro paints lights that never change; these are laid over them.
struct SignalLooks {
    // By [north-south is the boulevard][east-west is the boulevard][phase]; see Lights in network.hpp.
    std::uint16_t models[2][2][6];
};

struct Fleet {
    std::vector<Model> models;
    std::vector<VehicleKind> kinds;
    SignalLooks signals;
    std::uint16_t seat = 0;  // nothing to see; people sit on it
};

Fleet make_fleet();
