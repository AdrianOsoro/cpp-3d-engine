// How to add something to the living world: police, buses, shops, weather ...
//
//   1. Write a class derived from Part, in files of its own under src/life.
//   2. Add one line for it to make_parts() in src/life/parts.cpp. That is all; Life steps it from then on.
//
// Every tenth of a second step() is called once. It looks at the Scene and adds what it wants to scene.orders. Nothing in
// a part may depend on real time, unordered containers or std random: the same seed and answers must give the same orders.
//
//   class Buskers : public Part {
//       const char* name() const override { return "buskers"; }
//       void step(Scene& scene) override {
//           if (id_ != 0 && scene.lost(id_)) { id_ = 0; }                       // the server no longer has it
//           if (id_ == 0 && scene.hour > 9 && scene.room_for_people(kPlace) && scene.may_appear(kPlace)) {
//               id_ = scene.take_ids(1);
//               scene.orders.mobs.push_back({id_, "villager", Mind::none, "", kPlace, 0});
//           }
//       }
//       int people() const override { return id_ == 0 ? 0 : 1; }                // its share of the common limit
//   };
//
// Traffic has what several parts need; see "For parts" in src/life/traffic.hpp:
//   scene.traffic.set_urgent(id, true)      everyone pulls over for it, and it may pass red lights
//   scene.traffic.send_to(id, place)        it turns towards that place at every junction
//   scene.traffic.hold(id, true)            it stops and stays, as at a bus stop
//   scene.traffic.close_lane(lane, a, b)    nobody drives in there until reopen()
//   scene.obstacle(place)                   vehicles stop for it, in the next step
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/noise.hpp"
#include "life/orders.hpp"

class Life;
class Network;
class Traffic;
class Walkways;
struct Fleet;
struct Limits;
struct Passerby;
enum class Setting : std::uint8_t;

class Scene {
public:
    double time;     // seconds since it all began
    double seconds;  // that this step takes
    double hour;     // by the game's sun, 0 to 24
    bool raining;
    const std::vector<Viewer>& viewers;
    const Network& network;    // lanes and junctions; network.atlas() knows cities, villages and ground
    const Walkways& walkways;  // pavements, crossings, paths
    const Fleet& fleet;
    const Limits& limits;      // from config/life.txt
    Traffic& traffic;
    Orders& orders;            // add to these

    ThingId take_ids(ThingId count);  // the first of so many new ids
    // Something that was ordered could not be made, or is gone. Told once, in the step after.
    bool lost(ThingId id) const;
    // Is there room under the common limit for one more person near this place?
    bool room_for_people(const Spot& at) const;
    // The same for vehicles. Life drives this one from now on, and removes it when it is far from everyone; ask
    // traffic.find(id) whether it is still there. Nothing if there is no room on that lane just now.
    std::optional<ThingId> add_vehicle(int lane, double front, std::string_view kind);

    bool is_built(double x, double z) const;        // the region has been built, and is loaded
    bool may_appear(const Spot& at) const;          // nobody would see it pop up there
    double nearest_viewer(double x, double z) const;
    Setting setting_at(double x, double z) const;
    void obstacle(const Spot& at);
    // Nobody who walks by goes into this piece of a walkway; who is in it walks on and out. Returns what reopen needs.
    int close_walkway(int way, double from, double to);
    void reopen_walkway(int closure);
    // The first of those who walk by there, alone and not standing about, belongs to the part from now on, which moves them
    // and removes them; they count as its people(). And back: not if somebody or a vehicle is in that very place.
    std::optional<Passerby> take_walker(int way, double from, double to);
    bool give_walker(const Passerby& walker);
    bool someone_in(int way, double from, double to) const;  // with their animals
    // The answer comes to heard() in the next step, with the same tag.
    void ask(const GroundQuestion& question, int tag);

private:
    friend class Life;
    Scene(Life& life, std::size_t part);
    Life& life_;
    std::size_t part_;
};

class Part {
public:
    virtual ~Part() = default;
    virtual const char* name() const = 0;
    virtual void step(Scene& scene) = 0;
    // People this part has in the world now. So many fewer walk by.
    virtual int people() const { return 0; }
    // For the report every few seconds, such as "3 patrols"; may be empty.
    virtual std::string summary() const { return {}; }

    // Answers, before the step that follows them:
    virtual void heard(Scene&, int /*tag*/, const GroundQuestion&, const Ground&) {}
    virtual void found(Scene&, ThingId, const Whereabouts&) {}  // for ids in orders.where; all parts are told
    virtual void no_way(Scene&, ThingId) {}                     // for orders.walks that could not be followed
};

// All of them, in the order in which they are stepped. Each gets a seed of its own.
std::vector<std::unique_ptr<Part>> make_parts(std::uint64_t seed);
