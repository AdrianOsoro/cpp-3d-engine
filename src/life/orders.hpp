// What the simulation tells the server, and what it hears back. Plain data: the network code sends it, tests read it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct Spot {
    double x = 0, y = 0, z = 0;
    friend bool operator==(const Spot&, const Spot&) = default;
};

// One block of a model, stretched to `size`. A model at yaw 0 faces +z, with its left at +x.
struct ModelPart {
    std::string block;
    float x, y, z;                 // its lowest corner, before it is turned
    float width, height, length;   // along x, y and z
    float qx = 0, qy = 0, qz = 0, qw = 1;
};

struct Model {
    std::string name;
    std::vector<ModelPart> parts;
};

using ThingId = std::uint32_t;

struct SpawnModel {
    ThingId id;
    std::uint16_t model;
    Spot at;
    float yaw, pitch;
};

enum class Mind : std::uint8_t {
    none,     // a puppet that is only moved
    limited,  // looks about and swims, but walks only where it is sent
    full,     // as in the ordinary game
};

struct SpawnMob {
    ThingId id;
    std::string type;
    Mind mind;
    std::string options;  // "variant=red;scale=0.8", see PROTOCOL.md
    Spot at;
    float yaw;
};

struct Step {
    ThingId id;
    Spot to;
    float yaw, pitch;
};

struct Walk {
    ThingId id;
    Spot to;
    float speed;  // times the mob's own speed
};

enum class GroundKind : std::uint8_t { none, ground, water, not_loaded };

struct GroundQuestion {
    int x, y, z;
    int reach;  // how far from y to look; 0 finds the highest
};

struct Ground {
    GroundKind kind = GroundKind::none;
    float height = 0;  // where feet or a hull would be
    int depth = 0;     // of water
    bool open_sky = false;
    std::string block;
};

struct Viewer {
    std::string name;
    Spot at;
    float yaw = 0, pitch = 0;
};

enum class Presence : std::uint8_t { gone, there, walking };

struct Whereabouts {
    Presence presence = Presence::gone;
    Spot at;
};

// Someone wants to get on a thing, or off it.
struct Boarding {
    std::string player;
    ThingId thing = 0;  // 0: they clicked, but hit nothing
    bool off = false;
};
struct Seat {
    std::string player;
    ThingId on = 0;
};
struct SetDown {
    std::string player;
    Spot at;
    float yaw = 0;
};

// Everything to send after one step of the simulation. Each list is answered in Answers, in the same order.
struct Orders {
    std::vector<ThingId> remove;
    std::vector<SpawnModel> models;
    std::vector<SpawnMob> mobs;
    std::vector<Step> steps;
    std::vector<Walk> walks;
    std::vector<GroundQuestion> questions;
    std::vector<ThingId> where;
    std::vector<Seat> seats;         // once everything new is there
    std::vector<SetDown> set_downs;  // before anything is removed
};

struct Answers {
    std::vector<Viewer> viewers;
    // One for each spawned model and mob, step and walk: was it done?
    std::vector<bool> models, mobs, steps, walks;
    std::vector<Ground> grounds;
    std::vector<Whereabouts> places;
    std::vector<Boarding> boardings;
    double hour = 12;  // by the game's sun, 0 to 24
    bool raining = false;
};
