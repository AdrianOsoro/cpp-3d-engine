// Where people belong. Whoever builds something also says who works there, where customers stand and sit, and what lies on
// show; the program that keeps the world alive (src/life/staff.hpp) reads it from the same generated region, so it never
// has to guess at a layout. One line for each, while building:
//
//     Posts& posts = world.posts();
//     posts.work(x, y, z, Dir::south, Role::baker);              // stands with feet at height y, faces south
//     posts.work(x, y, z, Dir::east, Role::guard).hours = hours::always;
//     posts.queue(x, y, z - 1, Dir::south, 4);                   // first in line faces south; three more behind
//     posts.seat(x, y, z, Dir::west);                            // y is the chair's own block; looks west
//     posts.browse(x, y, z, Dir::north);                         // a customer looks at the goods to the north
//     posts.ware(x + 0.5, y + 1.02, z + 0.5, "bread");           // an item that lies on a counter
//
// Coordinates are blocks of the world, not of the region. Nothing needs checking: once a region is complete, bring_people()
// (detail/people.hpp) drops every post that has no floor, no headroom, no way in on foot, or somebody else in it already,
// and moves feet up or down by up to a block to where the floor really is. It also finds counters, desks, ovens, anvils,
// chairs and fields by itself, so say only what cannot be seen from the furniture.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

enum class Dir : int;

namespace jobs {

// By the game's clock, 0 to 24. `to` may be smaller than `from`: then it is open past midnight.
struct Hours {
    std::uint8_t from = 0, to = 24;
    bool open(double hour) const {
        return from <= to ? hour >= from && hour < to : hour >= from || hour < to;
    }
    friend bool operator==(const Hours&, const Hours&) = default;
};

namespace hours {
inline constexpr Hours always{0, 24}, daylight{7, 19}, shop{8, 20}, bakery{6, 18}, office{8, 18}, school{8, 15}, food{9, 22}, tavern{11, 1}, evening{17, 24},
    commute{6, 20}, work{7, 18};
}

enum class Role : std::uint8_t {
    // Behind a counter or among tables:
    vendor, grill_cook, barista, ice_cream_seller, florist, greengrocer, keeper, cashier, baker, cook, waiter, barkeeper, receptionist, librarian, pharmacist,
    // Offices and services:
    office_worker, teacher, pupil, doctor, nurse, patient, priest, scholar, police, firefighter, guard, postman, sweeper, driver, attendant, steward,
    // With their hands:
    builder, farmer, gardener, smith, mechanic, artisan, miner, docker, fisher, factory_worker, courier, sailor, zookeeper, lifeguard, scientist,
    // Minding their own business:
    resident, chatter, reader, busker, listener, child, bather, bird_feeder, pigeon, pet, noble, tourist, commuter,
    // A place for whoever passes by: in a queue, before the goods, on a bench. The living fill these and move on.
    visitor
};
std::string_view name_of(Role role);

enum class Doing : std::uint8_t {
    stands,    // looks about
    serves,    // hands things over a counter
    works,     // swings a tool at what is in front
    walks,     // goes to and fro between the post and `to`, stopping at each
    talks,     // to the others of its scene
    reads,
    plays,     // runs about near its post
    performs,  // music
    sits,
    lies,
    queues,
    browses
};

inline constexpr float kTowardsWork = -1;

struct Post {
    double x = 0, y = 0, z = 0;  // where the feet are; for sits and lies, the top of what they sit or lie on
    float yaw = 0;               // 0 south, 90 west, 180 north, 270 east; kTowardsWork lets bring_people() find out
    Role role = Role::visitor;
    Doing doing = Doing::stands;
    Hours hours;
    int scene = 0;               // posts with the same number belong together: a stall and its queue, a chat, a class
    int place = 0;               // in a queue, 0 is the front
    double to_x = 0, to_z = 0;   // for walks; at the same height
    std::string trade;           // the kind or name of the shop, which decides what they wear: "Coles", "bakery"
    bool sheltered = true;       // under a roof, set by bring_people()

    Post& until(double x1, double z1) {  // walks between here and there
        doing = Doing::walks;
        to_x = x1 + 0.5;
        to_z = z1 + 0.5;
        return *this;
    }
};

// An item that lies on show while its owner is there.
struct Ware {
    double x, y, z;
    std::string item;
    float scale = 0.45F;
    float yaw = 0;
    Hours hours = hours::food;
};

class Posts {
public:
    // Whoever works or lives here. The role decides what they do and when; change the result if this one differs.
    Post& work(int x, int y, int z, Dir facing, Role role);
    Post& browse(int x, int y, int z, Dir facing, Hours open = hours::shop);
    Post& seat(int x, int y, int z, Dir facing, Role role = Role::visitor, double height = 0.5);
    // `length` places in a line that starts here; it runs away from `towards`, or along `along` if the room is short.
    void queue(int x, int y, int z, Dir towards, int length, Hours open = hours::shop);
    void queue(int x, int y, int z, Dir towards, int length, Hours open, Dir along);
    Ware& ware(double x, double y, double z, std::string_view item);
    // For generators that keep lists of named places: "work: bakery", "queue: Coles till", "police yard". What follows
    // "work: " or "queue: " may be any trade or shop; the words in it decide the role, the hours and the clothes, and
    // bring_people() lets the queue grow away from the counter. Other names nobody knows are ignored.
    void named(std::string_view name, int x, int y, int z);

    // Every place that was named, whether or not somebody belongs there; nothing is put on or right beside these.
    struct Place {
        int x, y, z;
    };
    const std::vector<Place>& kept_free() const { return kept_free_; }

    // Everything added until the next call belongs together. Returns its number.
    int begin_scene() { return scene_ = ++scenes_; }
    void end_scene() { scene_ = 0; }

    const std::vector<Post>& all() const { return posts_; }
    std::vector<Post>& all() { return posts_; }
    const std::vector<Ware>& wares() const { return wares_; }
    std::vector<Ware>& wares() { return wares_; }

    // Where one can walk at street level, set by bring_people(): for each column of the region the height of the feet in
    // half blocks above the region's lowest block, or 0. Rows run along x.
    std::vector<std::int16_t> street;
    // Of the posts asked for, those dropped because nobody could stand there or get there.
    int dropped = 0;

private:
    std::vector<Post> posts_;
    std::vector<Ware> wares_;
    std::vector<Place> kept_free_;
    int scenes_ = 0, scene_ = 0;
};

// What a role usually does, and when.
struct Habit {
    Doing doing;
    Hours hours;
};
Habit habit_of(Role role);
float yaw_towards(Dir facing);

}  // namespace jobs
