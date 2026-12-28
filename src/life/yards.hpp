// Pets that stay in one place: in gardens, in the pet shop and the shelter, and dogs that play off the lead in a fenced
// dog park with their owners. Where the places are comes from metro/pets.hpp; the ground in each is asked for once.
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "life/commons.hpp"
#include "life/part.hpp"
#include "life/puppet.hpp"
#include "life/vehicles.hpp"
#include "metro/pets.hpp"

namespace pets {

// What dogs fetch. Added to the models of the vehicles, as the plugin knows only one list.
void add_models(Fleet& fleet);

struct Resident {
    Puppet self;
    std::string type, options;
    Path path;           // empty while it stays where it is
    double along = 0, pace = 1;
    double pause = 0;
    bool goes_in = false, flees = false;
    Posture next = Posture::stand;  // what it does once it is there
    float next_pitch = 0;
};

// Somebody in the dog park, and their dog.
struct Regular {
    Resident person, dog;
    enum class Game : std::uint8_t { none, thrown, brings } game = Game::none;
    ThingId toy = 0;
    Spot from, to;
    double since = 0, flight = 1;
    int throws_left = 0;
    bool leaves = false;
};

struct Yard {
    metro::pets::Place place;
    std::optional<Commons> map;  // only where they walk about freely
    int asked = 0, heard = 0;
    bool usable = false, unloaded = false;
    double again = 0;            // when to look once more whether anyone should be there
    std::vector<Resident> residents;
    std::vector<Regular> regulars;
};

class Yards {
public:
    explicit Yards(std::uint64_t seed) : rng_(seed) {}

    // `dogs` are those that are out with somebody: cats keep away from them.
    void step(Scene& scene, const std::vector<Spot>& dogs, const std::function<bool(const Spot&, int)>& room);
    void heard(int tag, const Ground& ground);

    const std::map<int, Yard>& yards() const { return yards_; }  // those near a player
    int count() const;    // animals
    int people() const;
    // Something that can be adopted, by its id.
    const Resident* for_adoption(ThingId id) const;
    // It has found a home and belongs to somebody else now; its place stays empty for a while.
    void give_away(Scene& scene, ThingId id);

private:
    void learn(Scene& scene);
    void look_at_ground(Scene& scene);
    void fill(Scene& scene, Yard& yard, const std::function<bool(const Spot&, int)>& room);
    void run_resident(Scene& scene, Yard& yard, Resident& who, const std::vector<Spot>& dogs);
    bool run_regular(Scene& scene, Yard& yard, Regular& who);  // false when they have gone home
    void empty(Scene& scene, Yard& yard);
    bool walk(Scene& scene, Resident& who);                    // true while it is under way
    bool send(const Yard& yard, Resident& who, const Spot& to, double pace);
    std::optional<Spot> somewhere(const Yard& yard, const Spot& near, double least, double most);
    Spot in_pen(const metro::pets::Place& place);
    Resident make(Scene& scene, std::string type, std::string options, const Spot& at);

    Rng rng_;
    std::set<RegionKey> known_;
    std::vector<metro::pets::Place> places_;
    std::map<int, Yard> yards_;  // by index in places_
};

}  // namespace pets
