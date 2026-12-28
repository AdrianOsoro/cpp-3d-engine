// Every vehicle: its size, how it drives, and what it is made of. Measures are in blocks, in proportion to a player of
// 1.8 blocks and lanes of 3.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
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

// A place to sit, from the vehicle's middle on the ground: x to the left, z ahead, y the height of the cushion. A head
// reaches about 1.2 above it.
struct VehicleSeat {
    double x, y, z;
    bool backwards = false;
};

// What a vehicle can show besides its plain look. Each is a small model laid over it, put at the same place and turned
// the same way: so a lamp is lit by spawning one, and put out by removing it.
enum class Show : std::uint8_t { night_lights, brake_lights, left_signal, right_signal, flash_a, flash_b, wheels_left, wheels_right };
inline constexpr std::size_t kShows = 8;
inline constexpr std::uint16_t kNoModel = 0xffff;
struct Shows {
    std::array<std::uint16_t, kShows> models{kNoModel, kNoModel, kNoModel, kNoModel, kNoModel, kNoModel, kNoModel, kNoModel};
    std::uint16_t& operator[](Show show) { return models[static_cast<std::size_t>(show)]; }
    std::uint16_t operator[](Show show) const { return models[static_cast<std::size_t>(show)]; }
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
    double seat_x = 0;                 // like seat_y: how far to the left of the middle the model's own place is

    std::vector<VehicleSeat> seats = {};      // the driver's first
    Shows shows = {}, trailer_shows = {};
    std::vector<std::uint16_t> open_doors = {};  // laid over the look with the same index; empty if its doors stay shut
    double trailer_over = 0;  // how far a trailer reaches over the vehicle in front, beyond that length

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
    std::vector<int> parks;  // kinds seen in car parks; the common ones stand here more than once

    const VehicleKind* find(std::string_view name) const;
};

// All vehicles are drawn with the driver on the left and doors on the right, and are turned about if traffic keeps left.
// To be replaced by kDriveOnLeft of country/atlas.hpp as soon as that is there.
inline constexpr bool kTrafficOnTheLeft = true;

Fleet make_fleet();

// How far away a part is still drawn, in blocks: small ones vanish first, so that a distant vehicle costs little. The
// plugin follows the same rule; see PROTOCOL.md.
double seen_from(const ModelPart& part, const Model& of);
// What is left of a model at that distance. Also good for vehicles that nobody comes near.
Model simplified(const Model& model, double distance);
