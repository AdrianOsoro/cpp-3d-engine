// Figures of bronze and stone, and what they stand on.
#pragma once

#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "core/world.hpp"

namespace real::statues {

// A figure is first drawn here and then stamped into the world, so that both regions of a border know all of it.
struct Sketch {
    std::map<Vec3, std::string, ByChunk> blocks;  // places in the world, and what stands there
    struct Words {
        Vec3 at;
        ::SignText text;
    };
    std::vector<Words> words;
};

// A place to build on. `right` and `front` count from the middle as someone standing behind the figure sees it; `h` 0 is
// the first block above the ground.
struct Place {
    Sketch& sketch;
    int x, y, z;
    Dir out;  // the way it looks
    std::uint64_t seed;

    Dir right() const { return turn(out, 1); }
    void put(int r, int h, int f, std::string_view block) const;
    Vec3 spot(int r, int h, int f) const;
    std::string_view get(int r, int h, int f) const;  // empty where nothing was drawn
    Place at(int r, int h, int f) const;
    Place turned(int quarters) const { return {sketch, x, y, z, turn(out, quarters), seed}; }
    // Square courses of masonry, each of this half width; gives the height above them.
    int courses(int from, std::initializer_list<int> halves, std::string_view stone) const;
};

// What a figure is made of. `post` is half a block wide: legs, necks, thin things; `plate` is a trapdoor: arms, cloaks,
// wings; `rod` lies or stands: swords, spears, outstretched arms.
struct Stuff {
    std::string full, cut, post, plate, rod, head;
    std::string stairs(Dir up, bool upside_down = false) const;
    std::string slab(bool top = false) const;
    std::string flat(Dir outward) const;  // a plate that hugs the block on its inner side
    std::string shelf(bool top) const;    // the same, lying
    std::string bar(Dir along) const;
    std::string stick() const;            // upright
};
Stuff bronze(std::string_view age);       // dark: almost black; exposed: brown; weathered: brown-green; oxidized: green
const Stuff& marble();
const Stuff& sandstone();
const Stuff& bluestone();
Stuff painted(std::string_view colour);

enum class Pose : std::uint8_t { still, reaching, raising, folded, walking, bowing };
void upper_body(const Place& p, const Stuff& s, Pose pose = Pose::still);  // chest, arms and head
void hero(const Place& p, const Stuff& s, Pose pose = Pose::still);      // three and a half blocks, for a high plinth
void person(const Place& p, const Stuff& s, Pose pose = Pose::still);    // life size
void robed(const Place& p, const Stuff& s, Pose pose = Pose::still);     // a woman or a figure in a long robe
void child(const Place& p, const Stuff& s, Pose pose = Pose::still);
void seated(const Place& p, const Stuff& s);
void bust(const Place& p, const Stuff& s);
void rider(const Place& p, const Stuff& s, Pose pose);                   // horse and rider, seven blocks long at most
void rearing(const Place& p, const Stuff& s);
struct Animal {
    int length = 3;               // of the body
    bool tall = false, tail = true, mane = false, ears = true;
};
void animal(const Place& p, const Stuff& s, const Animal& kind);
void bird(const Place& p, const Stuff& s, int high);
void fish(const Place& p, const Stuff& s);

void obelisk(const Place& p, std::string_view stone, int high);
void basin(const Place& p, int radius, const std::string& stone);        // round, with still water
void bowls(const Place& p, int tiers, const std::string& stone, int from);
void rotunda(const Place& p, int radius, int high, const std::string& stone, const std::string& roof);
void abstract(const Place& p);                                           // shapes of our own, by the seed
void rockery(const Place& p, int radius, int high);

}  // namespace real::statues
