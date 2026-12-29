// People at stations: they come in from the pavement, go through the hall to a platform, wait where a door will stop, get on;
// others get off and go out to the street, where they are ordinary walkers again.
#pragma once

#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "life/life.hpp"
#include "life/part.hpp"
#include "life/real_trains.hpp"
#include "life/station_map.hpp"

class StationPeople {
public:
    explicit StationPeople(std::uint64_t seed) : rng_(seed) {}
    void step(Scene& scene, const Railway& railway);
    int people() const { return static_cast<int>(people_.size()); }
    std::string summary() const;
    void wait() const;  // for tests: until what goes on beside the game is done

    struct Exit {
        int way = 0;       // the pavement
        double along = 0;
        Spot at;
    };
    struct Door {
        Spot inside, waits;                              // in the train, and on the platform before it
        std::vector<std::shared_ptr<const Path>> out;    // to each exit; null if there is no way
    };
    struct Stop {
        Spot middle;                                     // of the train that stands there
        std::vector<Door> doors;
    };
    struct Station {
        std::string name;
        Spot at;
        std::vector<Exit> exits;
        std::vector<Stop> stops;
    };
    struct Person {
        Passerby who;
        enum class Does : std::uint8_t { comes, waits, boards, alights, goes } does = Does::comes;
        std::string station;
        std::size_t stop = 0, door = 0, exit = 0;
        double along = 0, since = 0;                     // along the way out, from the platform
    };
    const std::vector<Person>& all() const { return people_; }
    const std::map<std::string, Station>& stations() const { return stations_; }
    int boarded() const { return boarded_; }
    int alighted() const { return alighted_; }

    static constexpr std::size_t kMost = 60;             // near one player

private:
    struct Order;
    static Station find_ways(Order order);
    void look_for_stations(Scene& scene, const Railway& railway);
    void come_in(Scene& scene, const Station& station);
    void serve(Scene& scene, const Railway& railway, const Station& station);
    bool move(Scene& scene, Person& person, const Spot& to, double pace);
    bool live(Scene& scene, Person& person);

    Rng rng_;
    std::map<std::string, Station> stations_;
    std::map<std::string, std::size_t> known_;           // how much each station was made from
    std::future<Station> coming_;
    std::vector<Person> people_;
    std::map<int, double> emptied_;                      // trains whose passengers have got off here, by number
    int version_ = -1, boarded_ = 0, alighted_ = 0;
};
