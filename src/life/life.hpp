// The whole simulation: keeps vehicles, people and animals round every player, and says what the server must do. It
// knows nothing about the network. The same seed, players and answers always give the same orders.
#pragma once

#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "life/cast.hpp"
#include "life/commons.hpp"
#include "life/limits.hpp"
#include "life/network.hpp"
#include "life/orders.hpp"
#include "life/part.hpp"
#include "life/real_walks.hpp"
#include "life/ships.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"
#include "life/walkways.hpp"

struct Passerby {
    ThingId id = 0;  // its followers come right after it
    Stroller stroller;
    Setting setting = Setting::city;
    int way = 0;
    double along = 0;
    int direction = 1;
    double aside = 0;          // to the right of the middle of the way
    double held_up = 1e9;      // the pace of someone close ahead
    double pause = 0;          // seconds it still stands
    double waited = 0;         // in front of a crossing or a vehicle
    int waits_for = -1;        // the crossing it wants to take
    double arrives_at = 0;
    Spot waits_at;             // on the real map: where it stands meanwhile
    Pose pose;
    std::vector<Pose> trail;   // where it has been, the latest last
};

// Someone who strolls about in a square, stands for a while, and strolls on.
struct Idler {
    ThingId id = 0;
    int common = 0;
    double pace = 1.2;
    double pause = 0;
    Path path;           // empty while it stands
    double along = 0;
    Spot at;
};

struct Roamer {
    ThingId id = 0;
    Moves moves = Moves::walks;
    bool people = false;
    Spot home, at;
    double reach = 12, pace = 1, least_rest = 3, longest_rest = 14;
    double rest = 0;           // seconds until it wants to go somewhere
    double walking = 0;        // seconds it has been under way; 0 when it stands
    bool asked = false;
};

class Life {
public:
    static constexpr double kStepSeconds = 0.1;

    // With roads of the real map it is Victoria that comes to life, and nothing of the invented world.
    explicit Life(std::uint64_t seed, Limits limits = {}, std::shared_ptr<const RealRoads> real = nullptr);
    // Beside those of make_parts(); for tests.
    void add_part(std::unique_ptr<Part> part) { parts_.push_back(std::move(part)); }
    const Part* part(std::string_view name) const;  // null if there is none of that name

    // Takes in the answers to the last orders and gives the next.
    Orders step(const Answers& answers);

    // Others who put people into the world (at work, behind counters) say here how many of them are near each player. They
    // count towards the common limit, and so many fewer walk by.
    void set_people_at_work(int near) { at_work_ = near; }
    // Everyone within a distance, whatever they do, except those at work.
    int people_near(const Spot& at, double reach) const;
    int vehicles_near(const Spot& at, double reach) const;
    int trams_near(const Spot& at, double reach) const;  // they are vehicles too
    int animals_near(const Spot& at, double reach) const;
    const Limits& limits() const { return limits_; }

    // From 0 to 1: with less, nothing new comes until fewer are left. For a server that cannot keep up.
    void set_busyness(double share);

    const Fleet& fleet() const { return fleet_; }
    const Network& network() const { return network_; }
    const Walkways& walkways() const { return walkways_; }
    const Traffic& traffic() const { return traffic_; }
    const Shipping& shipping() const { return shipping_; }
    const std::vector<Passerby>& walkers() const { return walkers_; }
    const std::vector<Idler>& idlers() const { return idlers_; }
    const std::vector<Roamer>& roamers() const { return roamers_; }
    double time() const { return time_; }
    std::string summary() const;

private:
    friend class Scene;
    // Why a question about the ground was asked.
    struct Purpose {
        enum class Kind : std::uint8_t { is_built, new_band, join_band, next_goal, car_park, post, common, part } kind;
        RegionKey region{};       // is_built
        double expected = 0;      // height, for is_built and post
        ThingId roamer = 0;       // next_goal
        std::size_t index = 0;    // a post, a car park, a common, or a band waiting for its members
        int member = 0;           // or the tag of a part's question; `index` is the part
    };
    struct Watcher {
        Viewer viewer;
        double since = 0;  // when it came
        double vx = 0, vz = 0;  // how it moves, blocks a second
        double speed() const { return std::hypot(vx, vz); }
    };
    struct CarPark {
        double x0, z0, x1, z1, y;
        enum class State : std::uint8_t { unknown, asked, yes, no } state = State::unknown;
        int answers = 0, right = 0;
        std::vector<ThingId> cars;
        bool filled = false;
    };
    // Someone who always stands in the same place.
    struct Post {
        Spot at;
        float yaw;
        Being who;
        std::string standing_on;  // part of the block's name, or empty for any
        ThingId id = 0;
        bool asked = false;
        double again = 0;         // when to try once more
    };
    struct WaitingBand {
        Band band;
        Spot home;
    };
    struct Common {
        Commons map, next;         // the one in use, and one that is being asked for
        bool usable = false;
        double cells_each = 60;    // ground for one person
        int asked = 0, heard = 0;
        bool unloaded = false;
        double again = 0;          // when to ask once more, as something may have been built
        Spot middle;
    };

    std::map<const WalkPlan::Square*, int> square_keys_;  // only looked up, never gone through: addresses differ from run to run
    std::map<int, const WalkPlan::Square*> squares_;

    void hear(const Answers& answers);
    void hear_ground(const Purpose& purpose, const GroundQuestion& question, const Ground& ground);
    void explore();
    void ask(const GroundQuestion& question, const Purpose& purpose);
    ThingId take_ids(ThingId count);
    double nearest_viewer(double x, double z) const;
    bool appears_ahead(const Watcher& watcher, const Spot& at) const;
    static double away_from(const Watcher& watcher, double x, double z);
    bool may_appear(const Spot& at) const;
    bool is_built(double x, double z) const;
    Setting setting_at(double x, double z) const;
    double expected_ground(double x, double z) const;
    bool on_roadway(double x, double z) const;

    void run_traffic();
    void spawn_vehicles(const Watcher& watcher, bool trams);
    void order_vehicle(const Vehicle& vehicle, bool is_new);
    void drop_vehicle(std::size_t index);
    void run_signals();
    void run_parking();
    void run_walkers();
    Stroller pick_someone(Setting setting, const Spot& at);
    bool road_is_clear(const Walkway& crossing, double seconds) const;
    bool tram_is_near(const Walkway& way, double from, double to) const;
    std::optional<Spot> out_of_the_way(const Passerby& w) const;
    static bool is_on_tracks(const Walkway& way, double along);
    bool enters_tracks(const Walkway& way, double before, double next) const;
    bool holds_up_somebody(const Walkway& crossing) const;
    void advance(Passerby& walker);
    int close_walkway(int way, double from, double to);
    bool is_shut(int way, double before, double next) const;
    bool someone_in(int way, double from, double to) const;
    Body walking_body(const Passerby& walker, double along, double size) const;
    bool is_among_vehicles(const Passerby& walker) const;
    Spot round_vehicles(const Spot& from, const Spot& to) const;
    void order_walker(Passerby& walker, bool is_new);
    void spawn_walkers(const Watcher& watcher);
    void run_commons();
    void run_idlers();
    void spawn_idlers(const Watcher& watcher);
    bool room_for_people(const Watcher& watcher) const;
    double walker_density(const Walkway& way, const Spot& at) const;
    void run_posts();
    void run_roamers();
    void scout(const Watcher& watcher);
    void run_ships();
    void run_parts();
    int people_in_parts() const;
    Spot model_place(const VehicleKind& kind, const Body& body) const;

    Limits full_, limits_;
    Rng rng_;
    std::uint64_t woods_;
    Fleet fleet_;
    Network network_;
    Walkways walkways_;
    Traffic traffic_;
    Shipping shipping_;
    double time_ = 0;
    long steps_ = 0;
    ThingId next_id_ = 1;

    std::vector<Watcher> watchers_;
    std::set<RegionKey> built_;
    std::map<RegionKey, double> look_again_;
    Orders orders_, sent_;
    std::vector<Purpose> purposes_, sent_purposes_;
    std::set<ThingId> lost_;

    std::map<ThingId, Spot> last_place_;            // of vehicles, so that standing ones are not sent again
    std::map<int, std::pair<int, ThingId>> signals_;  // by junction: the phase shown, and by which model
    bool tracks_known_ = false;  // where all tracks near the players lead
    std::vector<CarPark> car_parks_;
    std::set<RegionKey> with_car_parks_;
    std::vector<Passerby> walkers_;
    struct ClosedWay {
        int way;
        double from, to;
    };
    std::map<int, ClosedWay> closed_ways_;          // pieces that nobody walks into, by number
    int next_closed_way_ = 0;
    std::map<int, Common> commons_;                 // by place: region and block
    std::vector<Idler> idlers_;
    std::vector<Post> posts_;
    std::vector<Roamer> roamers_;
    std::vector<WaitingBand> bands_;
    int at_work_ = 0;
    std::vector<std::unique_ptr<Part>> parts_;
    std::vector<Viewer> viewers_;
    std::vector<Obstacle> obstacles_;              // from parts, for the next step
    double hour_ = 12;
    bool raining_ = false;
};
