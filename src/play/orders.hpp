// What players did, and what the server must do for them. Plain data, like life/orders.hpp; see 0x30 to 0x39 in
// PROTOCOL.md. It has things and questions of its own, so that it can also be sent between two steps of the rest.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "life/orders.hpp"

namespace play {

enum class Happening : std::uint8_t {
    joined = 1,
    left,
    clicked_thing,  // thing, left_button, sneaking
    clicked_block,  // x y z, text is its state; always the right button
    clicked_air,    // with the left button
    wants_out,      // of thing; text is "gone" if they are out already
    picked,         // thing is the menu's number, x the choice
    closed,         // thing is the menu's number
    command,        // text is the command and what follows it
    sent,           // a journey is over; arrived says whether there was anywhere to stand
    caught,         // text is the fish
    used,           // text is the tag of the item
};

struct PlayerEvent {
    Happening what;
    std::string player;
    ThingId thing = 0;
    bool left_button = false, sneaking = false, arrived = false;
    int x = 0, y = 0, z = 0;
    std::string text = {};
};

// What someone in a seat holds down.
struct Keys {
    std::string player;
    ThingId thing = 0;
    bool forward = false, back = false, left = false, right = false, jump = false, sneak = false, sprint = false;
    float yaw = 0, pitch = 0;
};

struct Seating {
    std::string player;
    ThingId on;
    Spot refuge;  // where they are put if the seat vanishes
};

enum class Where : std::uint8_t { chat, action_bar, title, sound };
struct Words {
    std::string player;
    Where where;
    std::string text;  // title and subtitle are two lines; a sound is its name
};

struct Choice {
    std::string item, name, note;
};
struct Menu {
    std::string player;
    std::uint32_t number;
    std::string title;
    std::vector<Choice> choices;  // 1 to 54
};

struct Exchange {
    std::string player;
    bool gives;  // to the player; otherwise takes
    std::string item;
    int count;
    std::string label = {};  // what it is called, if not by its own name
    std::string tag = {};    // comes back in `used`
};

// Something invisible that can be clicked. Its place is the middle of its lowest side.
struct Handle {
    ThingId id;
    Spot at;
    float width, height;
};

struct Search {
    int x0, y0, z0, x1, y1, z1;  // both corners included; at most 32768 blocks
    std::vector<std::string> names;
};
struct FoundBlock {
    int x, y, z;
    std::string state;
};

struct DoorOrder {
    int x, y, z;
    bool open;
};

struct PlayOrders {
    std::vector<GroundQuestion> questions;
    std::vector<Search> searches;
    std::vector<SetDown> set_downs;
    std::vector<ThingId> remove;
    std::vector<SpawnModel> models;
    std::vector<SpawnMob> mobs;
    std::vector<Handle> handles;
    std::vector<Step> steps;
    std::vector<Seating> seats;
    std::vector<DoorOrder> doors;
    std::vector<Exchange> exchanges;
    std::vector<Words> words;
    std::vector<Menu> menus;
    std::vector<SetDown> journeys;  // to places that need not be loaded; `sent` tells when they are over
};

// Lists of bool and ground answer the lists of the orders, in the same order.
struct PlayNews {
    std::vector<PlayerEvent> events;
    std::vector<Keys> keys;
    double hour = 12;  // by the game's sun, 0 to 24
    bool raining = false;
    std::vector<Ground> grounds;
    std::vector<std::vector<FoundBlock>> found;
    std::vector<bool> models, mobs, handles, steps, seats, exchanges, menus, journeys;
};

}  // namespace play
