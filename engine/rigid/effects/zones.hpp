// Zones: places in the air that notice who comes and who goes, such as before a door, at a finish line or over a pit. They push nothing.
//
//   Zones zones;
//   const ZoneId before_door = zones.add({.half = {2, 1, 2}}, {door, {}});
//   world.step(kStep);
//   for (const ZoneEvent& event : zones.look(world)) { ... }
//
// Whoever is so fast that one step takes them in and out again is noticed too: they come and go within that step. Only what can move is
// noticed, asleep or awake; ground and walls are not. A walker is no body of the world, so a game names it as a guest.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct ZoneId {
    std::uint32_t slot = UINT32_MAX, round = 0;
    friend bool operator==(ZoneId, ZoneId) = default;
};

struct Guest {  // who is no body of the world, but is noticed like one
    std::uint32_t name = 0;  // the game's own number for them; no two may have the same
    Solid solid;             // if it is a hull, whoever gave it keeps that one alive until look() is over
    Transform where;
    Vec3 moved{};            // since the last look
};

struct Visitor {
    BodyId body;                    // of a guest: BodyId{}
    std::uint32_t guest = 0;        // of a body: 0
    bool is_guest = false;
    friend bool operator==(const Visitor&, const Visitor&) = default;
};

struct ZoneEvent {
    ZoneId zone;
    Visitor who;         // a body that has just been removed goes as well, so ask World::alive before anything else
    bool comes = false;  // or goes
};

class Zones {
public:
    ZoneId add(const Solid& solid, const Transform& where);  // a zone only looks at its hull, if it is one: keep that alive for as long as the zone
    bool remove(ZoneId id);  // nobody is told to have gone
    bool alive(ZoneId id) const { return id.slot < zones_.size() && zones_[id.slot].alive && zones_[id.slot].round == id.round; }

    // These ask for a zone that is alive.
    void move(ZoneId id, const Transform& where) { zones_[id.slot].where = where; }
    const Transform& where(ZoneId id) const { return zones_[id.slot].where; }
    std::span<const Visitor> inside(ZoneId id) const { return zones_[id.slot].inside; }  // bodies first, each in the order of their numbers

    // Call it once after each step. What has changed since the last look: zone by zone, first the bodies and then the guests, in the order of
    // their numbers; of one visitor, coming before going. So it is the same on every run. The list is good until the next look.
    std::span<const ZoneEvent> look(const World& world, std::span<const Guest> guests = {});
    // How many flew so far in a step that they were looked for at a thousand places only, and were found at none: they may have been in between. Since the start.
    std::size_t coarse() const { return coarse_; }

private:
    struct Zone {
        Solid solid;
        Transform where;
        std::vector<Visitor> inside;
        std::uint32_t round = 0;
        bool alive = false;
    };
    struct Seen {
        Visitor who;
        bool stays = false;  // is inside now, and has not only passed through
    };
    void see(const Zone& zone, const Visitor& who, const Solid& solid, const Transform& where, Vec3 moved);
    void compare(std::uint32_t slot);

    std::vector<Zone> zones_;
    std::vector<std::uint32_t> free_;
    std::vector<ZoneEvent> events_;
    std::vector<Passing> near_;  // these three are only kept so that nothing asks the heap each step
    std::vector<Seen> seen_;
    std::vector<Guest> guests_;
    std::size_t coarse_ = 0;
};

}  // namespace engine::rigid
