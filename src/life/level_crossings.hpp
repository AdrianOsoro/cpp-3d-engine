// Where streets and paths cross the tracks of trains on the level: gates that come down before a train, and stay down until
// it is over.
//
// The gates are not trusted to be in time. A train may only drive on to a crossing once its gates are down and nobody is
// left between them; until then it brakes before it. So whatever is slow or stands in the way costs time, and is never hit.
#pragma once

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "life/part.hpp"
#include "life/real_trains.hpp"

// A gate's arm by its length, for make_fleet().
std::vector<Model> gate_models();

class LevelCrossings {
public:
    enum class State : std::uint8_t { open, closing, shut };
    // A piece of a lane or a walkway that lies over the tracks, with its room.
    struct Piece {
        bool walk = false;
        int way = 0;
        double from = 0, to = 0;
        int closure = -1;
    };
    struct Arm {
        Spot at;
        float yaw = 0;  // the way it points when it is down
        int length = 0;
        ThingId id = 0;
        double shown = 0;
    };
    struct Site {
        Spot at;
        double reach = 0;          // everything that belongs to it lies within
        std::vector<Piece> pieces;
        std::vector<Arm> arms;
        State state = State::open;
        double since = 0;          // seconds in this state
        double held = 0;           // seconds that somebody has been in the way
        std::string by;            // who
        double lift = 1;           // of the arms: 1 up, 0 down
        bool is_new = true;        // found in this very step
    };

    // To be stepped before the trains drive: it tells each how far it may go.
    void step(Scene& scene, Railway& railway);
    const std::vector<Site>& sites() const { return sites_; }
    // Has everything been looked at, so that trains may come?
    bool ready(const Network& network, const Railway& railway) const;
    std::string summary() const;
    int displays() const { return displays_; }

private:
    struct Over {
        std::size_t site;
        double from, to;  // along the train's route
    };
    void find(const Scene& scene, const Railway& railway);
    void add(const Railway& railway, const Path& path, double begin, double end, bool walk, int way);
    void put_arms(const Network& network, Site& site) const;
    const std::vector<Over>& on_the_way(const Train& train);
    void close(Scene& scene, Site& site);
    void open(Scene& scene, Site& site);
    std::string who_is_in(const Scene& scene, const Railway& railway, const Site& site) const;
    void show(Scene& scene);

    std::vector<Site> sites_;
    std::size_t lanes_ = 0, ways_ = 0;  // so many have been looked at
    int version_ = -1;                  // of the tracks
    std::map<int, std::pair<std::shared_ptr<const Route>, std::vector<Over>>> over_;  // by the train's number
    std::map<int, std::uint16_t> models_;  // by length
    int displays_ = 0;
};
