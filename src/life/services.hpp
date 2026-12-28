// Public services and incidents: police, fire brigade, ambulance, rubbish collection, post, road works and the like. A
// director plans what happens round each player; everything that happens is a small play with vehicles, people and things,
// which always ends and always clears up. Vehicles drive by the same rules as all others, in Traffic.
#pragma once

#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "life/addresses.hpp"
#include "life/cast.hpp"
#include "life/commons.hpp"
#include "life/part.hpp"
#include "life/service_fleet.hpp"
#include "life/traffic.hpp"
#include "life/walkways.hpp"

namespace services {

enum class Happening : std::uint8_t {
    // Things one goes to have a look at. At most two of them at a time near a player.
    traffic_stop, checkpoint, broken_light, chase, fire, bin_fire, ambulance_call, accident, road_works, breakdown,
    // Everyday work.
    foot_patrol, mounted_patrol, cart_check, speed_check, drive_past, rubbish_round, post_round, road_sweeper, broom, bus_inspection, window_cleaning, gardening,
    snow_plough, school_crossing,
};
inline constexpr int kHappenings = static_cast<int>(Happening::school_crossing) + 1;
std::string_view name_of(Happening what);
std::optional<Happening> happening_named(std::string_view name);
constexpr bool is_big(Happening what) { return what <= Happening::breakdown; }

// How likely each is, by place, weather and hour; 0 where it does not belong.
double likelihood(Happening what, Setting setting, Climate climate, double hour);

struct ServiceLimits {
    int people = 36, all_people = 80;
    int things = 90, all_things = 220;      // cones, hoses, smoke
    int big_near = 2, small_near = 3;
    int vehicles = 9, all_vehicles = 20;
};

// What the rest of the simulation lets the services see and do in one step.
struct ServiceWorld {
    double time;
    double seconds;                         // since the last step
    const std::vector<Viewer>& viewers;
    const Network& network;
    const Walkways& walkways;
    const Fleet& fleet;
    Traffic& traffic;
    Orders& orders;
    std::function<bool(ThingId)> lost;
    std::function<bool(const Spot&)> may_appear;           // nobody would see it pop up there
    std::function<bool(double, double)> is_built;
    std::function<Setting(double, double)> setting_at;
    std::function<ThingId(ThingId)> take_ids;
    std::function<void(const GroundQuestion&, int)> ask;    // the answer comes by hear(), with the same number
    std::function<std::optional<ThingId>(int, double, int)> add_vehicle;  // on a lane, how far along it, of which kind
    std::function<void(ThingId)> drop_vehicle;
    int most_vehicles;                      // on the road altogether, others included
};

class Services : public Part {
public:
    explicit Services(std::uint64_t seed);

    const char* name() const override { return "services"; }
    void equip(Fleet& fleet) override { own_ = add_services(fleet); }
    void step(Scene& scene) override;
    void heard(Scene& scene, int tag, const GroundQuestion& question, const Ground& ground) override;
    bool holds_up(ThingId passer_by, const Spot& at) override;  // it stops for a while and is turned towards what happens
    bool signals_out(int junction) const override;
    int people() const override;
    std::string summary() const override;

    // Makes one thing happen near a player, as soon as there is a place for it. For trying things out.
    void request(Happening what) { requests_.push_back(what); }
    // Whether anything happens by itself.
    void set_director(bool on) { directs_ = on; }
    void set_limits(const ServiceLimits& limits) { limits_ = limits; }

    int people_near(const Spot& at, double reach) const;
    int things() const;

    struct Report {
        Happening what;
        double started, ended;             // the end is 0 while it goes on
        Spot at;
        bool success;                      // it got as far as it was meant to
    };
    const std::vector<Report>& history() const { return history_; }
    std::size_t under_way() const { return incidents_.size(); }
    int big_ones_near(const Spot& at) const;
    // What stands on the road, for checking that nobody drives into it.
    std::vector<Body> road_things() const;

private:
    void step(const ServiceWorld& world);
    // A piece of ground that has been asked for cell by cell, on which people find their way.
    struct Survey {
        int number = 0;
        Commons map;
        int cells = 0, asked = 0, heard = 0;
        bool unloaded = false, finished = false;
        std::vector<char> grass;           // by cell
        std::vector<Ground> grounds;
    };
    // Along the pavements, round a block.
    struct Beat {
        int way = -1;
        double along = 0;
        int direction = 1;
        double aside = 0;
        int blocks = 0;                    // corners turned
    };
    struct Actor {
        ThingId id = 0;
        int role = 0;
        Being who;
        Spot at;
        double yaw = 0;
        double pace = 1.5;
        Path way;
        double along = 0;
        std::optional<double> faces;       // when it has arrived
        std::optional<Beat> beat;
        double pause = 0;
        ThingId boards = 0;                // the vehicle it goes to
        ThingId follows = 0;               // another actor, at some distance
        double distance = 0;
        int rides_on = -1;                 // a thing it stands on
        double ahead = 0, left = 0;
        bool busy = false;                 // it works with its hands
        double turned = 0;                 // when it last moved about
        bool leaves = false;               // it vanishes as soon as nobody looks
        double leaves_since = 0;
        bool on_road = true;               // traffic stops for it
        bool gone = false;
        std::vector<Pose> trail;
    };
    struct Thing {
        int number = 0;
        ThingId id = 0;
        std::uint16_t model = 0;
        Spot at;
        double yaw = 0, pitch = 0;
        // Or fixed to something that moves: a vehicle, or a person who pushes or carries it.
        ThingId on_vehicle = 0;
        ThingId with = 0, and_with = 0;    // between two people, if there are two
        Spot offset;                       // x to the left, z ahead
        double turn = 0;
        bool lamp = false;
        bool on_road = false;
        double rises = 0, born = 0;        // smoke
        int age = 0;
        Spot drifts;
        Spot sent;                         // what the server knows
        double sent_yaw = 0, sent_pitch = 0;
        bool gone = false;
    };
    struct Car {
        ThingId id = 0;
        int kind = 0;
    };
    struct Smoke {
        Spot at;
        double strength = 1;               // puffs a second
        double due = 0;
        bool small = false;
    };
    struct Incident {
        int number = 0;
        Happening what{};
        Spot at;                           // the middle of it
        double started = 0, since = 0;
        int stage = 0;
        bool over = false, success = false, attracts = false;
        Rng rng{0};
        Setting setting = Setting::city;
        int lane = -1;                     // where its main vehicle stops, and where along it
        double stop = 0, aside = 0;
        std::vector<Car> cars;
        std::vector<Actor> actors;
        std::vector<Thing> things;
        std::vector<int> closures, gates;
        std::optional<Smoke> smoke;
        int survey = 0;
        int junction = -1;
        double front_wall = 0;             // how far to the right of the lane something is built
        double height = 0;
        int count = 0;
        double next = 0;
        std::vector<Spot> spots;
        std::vector<int> route;
        std::map<ThingId, double> onlookers;  // seconds they still look
        std::vector<std::pair<ThingId, Spot>> to_turn;
        std::vector<int> pieces;           // things that are laid one after another
        ThingId other = 0;                 // a second vehicle that matters
        double angle = 0;
        double call_again = 0;             // after nobody could come
    };

    // ---- the director ----
    void direct(const ServiceWorld& world);
    bool try_to_start(const ServiceWorld& world, Happening what, const Viewer& viewer, Rng rng);
    bool has_room(const ServiceWorld& world, Happening what, const Spot& at) const;
    bool find_place(const ServiceWorld& world, Incident& i, const Viewer& viewer);
    bool find_halt(const ServiceWorld& world, Incident& i, const Viewer& viewer, std::uint16_t ways, double before, double after, double nearest, double farthest);
    bool find_beat(const ServiceWorld& world, const Viewer& viewer, Beat& beat, Rng& rng) const;

    // ---- the plays ----
    void run(const ServiceWorld& world, Incident& i);
    void run_traffic_stop(const ServiceWorld& world, Incident& i);
    void run_checkpoint(const ServiceWorld& world, Incident& i);
    void run_broken_light(const ServiceWorld& world, Incident& i);
    void run_chase(const ServiceWorld& world, Incident& i);
    void run_patrol(const ServiceWorld& world, Incident& i);
    void run_mounted(const ServiceWorld& world, Incident& i);
    void run_cart_check(const ServiceWorld& world, Incident& i);
    void run_speed_check(const ServiceWorld& world, Incident& i);
    void run_fire(const ServiceWorld& world, Incident& i);
    void run_ambulance(const ServiceWorld& world, Incident& i);
    void run_accident(const ServiceWorld& world, Incident& i);
    void run_drive_past(const ServiceWorld& world, Incident& i);
    void run_road_works(const ServiceWorld& world, Incident& i);
    void run_breakdown(const ServiceWorld& world, Incident& i);
    void run_round(const ServiceWorld& world, Incident& i);
    void run_machine(const ServiceWorld& world, Incident& i);
    void run_broom(const ServiceWorld& world, Incident& i);
    void run_bus(const ServiceWorld& world, Incident& i);
    void run_windows(const ServiceWorld& world, Incident& i);
    void run_garden(const ServiceWorld& world, Incident& i);
    void run_school(const ServiceWorld& world, Incident& i);

    // ---- what plays are made of ----
    void next(const ServiceWorld& world, Incident& i) const;
    double in_stage(const ServiceWorld& world, const Incident& i) const { return world.time - i.since; }
    void end(const ServiceWorld& world, Incident& i, bool success);
    Spot place_by(const ServiceWorld& world, const Incident& i, double ahead, double right) const;
    double heading(const ServiceWorld& world, const Incident& i) const;  // yaw along the lane at its stop
    void survey(Incident& i, const Spot& middle, int size);
    Survey* survey_of(const Incident& i);
    bool surveyed(const ServiceWorld& world, Incident& i);  // ends the incident if the ground is no good
    void keep_clear_of_cars(const ServiceWorld& world, Incident& i);
    std::optional<Spot> free_spot(const Incident& i, const Spot& wish, double reach);
    // How far to the right of the lane one can walk before something stands in the way.
    double open_to(const ServiceWorld& world, const Incident& i, double ahead, double from, double to);

    bool is_wide(const ServiceWorld& world, const Incident& i) const;
    double kerb(const ServiceWorld& world, const Incident& i) const;  // from the lane's middle
    // Closes the lane beside what stands there, so far before and behind the stop; the others pass on the left.
    double pass_for(const ServiceWorld& world, const Incident& i, double width, double aside) const;
    bool close(const ServiceWorld& world, Incident& i, double behind, double ahead, double pass);
    bool is_closed(const ServiceWorld& world, const Incident& i) const;
    void reopen(const ServiceWorld& world, Incident& i);
    double shoulder(const ServiceWorld& world, const Incident& i, int kind) const;  // how far aside it stops
    // A vehicle that comes from somewhere out of sight to a halt; 0 if none can.
    ThingId call(const ServiceWorld& world, Incident& i, int kind, const Halt& halt, double least_drive, double pace = 1, std::optional<Place> from = std::nullopt);
    void send_home(const ServiceWorld& world, ThingId car, Place place, const Spot& near);
    void dismiss(const ServiceWorld& world, Incident& i, ThingId car);  // from now on it is one of many
    bool stands(const ServiceWorld& world, ThingId car) const;
    bool has_come(const ServiceWorld& world, Incident& i, ThingId car, double patience);
    void light_up(const ServiceWorld& world, Incident& i, ThingId car, bool amber = false);
    void lights_off(Incident& i, ThingId car);
    Spot door(const ServiceWorld& world, ThingId car, bool right, double ahead) const;

    Actor& bring(const ServiceWorld& world, Incident& i, int role, Being who, const Spot& at, double yaw);
    Actor& let_out(const ServiceWorld& world, Incident& i, int role, Being who, ThingId car, double back);
    Actor* actor(Incident& i, int role) const;
    void go(Incident& i, Actor& a, const Spot& to, std::optional<double> faces = std::nullopt);
    void board(const ServiceWorld& world, Incident& i, Actor& a, ThingId car, double back);
    void board_all(const ServiceWorld& world, Incident& i, ThingId car, double back);
    void leave(const ServiceWorld& world, Actor& a) const;
    static bool walks(const Actor& a) { return !a.way.points.empty(); }
    int still_out(const Incident& i) const;  // people who have not gone aboard yet
    void step_beat(const ServiceWorld& world, Actor& a);

    int put(const ServiceWorld& world, Incident& i, std::uint16_t model, const Spot& at, double yaw, double pitch = 0, bool on_road = false);
    int fix_to(const ServiceWorld& world, Incident& i, std::uint16_t model, ThingId car, const Spot& offset, double turn = 0);
    int give(const ServiceWorld& world, Incident& i, std::uint16_t model, ThingId who, const Spot& offset, double turn = 0, ThingId second = 0);
    static Thing* thing(Incident& i, int number);
    static void take_away(Incident& i, int number);

    void move_actors(const ServiceWorld& world, Incident& i);
    void move_things(const ServiceWorld& world, Incident& i);
    void puff(const ServiceWorld& world, Incident& i);
    void clear_up(const ServiceWorld& world, Incident& i, bool at_once);
    static double nearest_of_viewers(const ServiceWorld& world, const Spot& at);
    static double yaw_to(const Spot& from, const Spot& to) { return yaw_of(to.x - from.x, to.z - from.z); }
    void draw_onlookers(const ServiceWorld& world, Incident& i);

    std::uint64_t seed_;
    ServiceFleet own_;
    ServiceLimits limits_;
    Addresses addresses_;
    double busyness_ = 1, clock_ = 12;
    bool directs_ = true;
    std::vector<Happening> requests_;
    double request_again_ = 0;
    int next_number_ = 1;
    std::vector<Incident> incidents_;
    std::map<int, Survey> surveys_;
    std::vector<Report> history_;
    std::set<std::pair<long, int>> planned_;       // slots of time that have been dealt with, by place
};

}  // namespace services
