// Trains on the tracks of the real map: which there are, how they drive and wait for each other, and how they are shown.
//
// A train has its way from end to end from the start (RailNet). On it are places where it may wait without standing in
// anyone's way. It drives on from one to the next only once every bit of track between them is its own: no other train
// stands on it, may still drive there, or has a track that comes too near. So no two can ever touch, and as each track is
// used in one direction only, nobody waits for somebody who waits for them.
#pragma once

#include <chrono>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "life/part.hpp"
#include "life/rail_net.hpp"
#include "life/traffic.hpp"

struct TrainKind {
    std::string name;
    int cars = 6;
    double car_length = 23.4, gap = 0.4, width = 3.05, height = 4.0;
    double bogies = 7.9;  // from a car's middle
    double top_speed = 22;
    double length() const { return cars * car_length + (cars - 1) * gap; }
};
const std::vector<TrainKind>& train_kinds();
// How far behind a train's front the middles of its doors are.
std::vector<double> train_doors(int kind);
// All models that trains are shown with, for make_fleet(). They are found again by name.
std::vector<Model> train_models();

struct Train {
    int number = 0;  // each has its own
    int kind = 0;
    std::shared_ptr<const Route> route;
    double front = 0, speed = 0;
    double claimed = 0;              // up to here the track is its own
    std::vector<RailStop> stops;     // still to come, or where it stands now
    double stood = 0;                // seconds at that stop
    double stays = 30;
    bool doors_open = false;
    double waited = 0;               // seconds before a signal
};

// How the trains drive; it knows nothing of how they look.
class Railway {
public:
    explicit Railway(std::uint64_t seed) : rng_(seed) {}
    void add_region(RegionKey region, const RailPlan& plan) { net_.add_region(region, plan); }
    // After the last of several regions: finds the lines anew. That takes a while, so it can be done beside the game:
    // begin, go on with step(), and take the result over once it is there. Until then no train starts and no region may
    // be added.
    void begin_settle();
    bool settling() const { return coming_.valid(); }
    bool settle_is_ready() const { return coming_.valid() && coming_.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
    void wait() const {
        if (coming_.valid()) {
            coming_.wait();
        }
    }
    void finish_settle();
    void settle() {
        begin_settle();
        finish_settle();
    }
    const RailNet& net() const { return net_; }

    std::vector<std::shared_ptr<const Route>> routes(int kind) const;  // of all lines
    int version() const { return version_; }  // another number after each finish_settle()
    // Trains, by number, that may not drive beyond a place of their route for now.
    void bar(std::map<int, double> until) { barred_ = std::move(until); }

    // Where streets cross on the level, with their reach: no train starts there, and none waits there for a signal.
    void keep_clear(std::vector<std::pair<Spot, double>> places) { places_ = std::move(places); }

    // `unseen` says whether a train may appear or vanish at a place.
    void step(double seconds, const std::vector<Viewer>& viewers, const std::function<bool(const Spot&)>& unseen);
    const std::vector<Train>& trains() const { return trains_; }
    std::vector<Body> cars(const Train& train) const;
    double rear(const Train& train) const { return train.front - train_kinds()[static_cast<std::size_t>(train.kind)].length(); }
    static constexpr double kSeen = 150;     // from a player's eyes; beyond it trains come and go
    static constexpr int kNearOne = 4;       // trains near one player
    static constexpr std::size_t kMost = 12;

private:
    struct Line {
        std::vector<Leg> legs;
        std::vector<std::shared_ptr<const Route>> routes;  // by kind
        double rested = 1e9;                               // seconds since the last one left
    };
    struct Settled {
        RailNet net;
        std::vector<Line> lines;
        std::map<int, std::shared_ptr<const Route>> routes;  // of the trains under way, by number
    };
    static Settled work_out(RailNet net, const std::vector<int>& numbers, std::vector<std::vector<Leg>> under_way, const std::vector<int>& kinds);
    bool is_clear(const Route& route, double from, double to, int except) const;
    bool has_room(const Route& route, double from, double to, int except) const;
    static bool passes(const Route& route, double from, double to, const Spot& eye, double reach);
    void add_trains(const std::function<bool(const Spot&)>& unseen);
    bool put(Line& line, int kind, double front, const std::function<bool(const Spot&)>& unseen);
    void drive(Train& train, double seconds);
    static const Route& route_of(const Line& line, int kind) { return *line.routes[static_cast<std::size_t>(kind)]; }

    Rng rng_;
    RailNet net_;
    std::vector<Line> lines_;
    std::vector<Train> trains_;
    std::vector<Viewer> viewers_;
    bool stands_on_a_street(const Route& route, double front, double length) const;
    std::map<int, double> barred_;
    std::vector<std::pair<Spot, double>> places_;
    int next_number_ = 1, version_ = 0;
    double next_try_ = 0, time_ = 0;
    bool filled_ = false;
    std::future<Settled> coming_;  // last, so that it is waited for before anything it reads is gone
};

// What the player sees of it.
class LevelCrossings;
class StationPeople;
class RealTrains : public Part {
public:
    explicit RealTrains(std::uint64_t seed);
    ~RealTrains() override;
    const char* name() const override { return "trains"; }
    void step(Scene& scene) override;
    std::string summary() const override;
    int people() const override;
    const StationPeople& passengers() const { return *passengers_; }
    const Railway& railway() const { return railway_; }
    // For tests: waits for what goes on beside the game, so that the same seed gives the same however fast the computer is.
    void wait() const;
    const LevelCrossings& crossings() const { return *crossings_; }
    int displays() const { return displays_; }
    static constexpr int kMostDisplays = 150;  // for one player

private:
    struct Shown {
        ThingId id = 0;
        int look = -1;
        Spot at;
        float yaw = 0;
    };
    struct Car {
        Shown body, doors;
    };
    struct Look {
        std::uint16_t model = 0;
        int parts = 0;
    };
    void learn_looks(const Fleet& fleet);
    void show(Scene& scene, Shown& what, int look, const Spot& at, float yaw, float pitch);
    static void hide(Scene& scene, Shown& what);

    Railway railway_;
    std::unique_ptr<LevelCrossings> crossings_;
    std::unique_ptr<StationPeople> passengers_;
    std::set<RegionKey> asked_;
    bool settled_ = true;
    std::optional<RegionKey> loading_;
    std::future<RailPlan> plan_;
    std::vector<Look> looks_;
    std::map<int, std::vector<Car>> cars_;  // by the train's number
    int displays_ = 0;
};
