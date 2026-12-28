// Kangaroos, wallabies, koalas, wombats, emus, echidnas, birds and little penguins: the game has none of them, so each is
// a small model that hops, walks, flies or sits. They live only where the world is Australian.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "life/orders.hpp"
#include "life/part.hpp"
#include "life/vehicles.hpp"

namespace wildlife {

enum class Species : std::uint8_t { kangaroo, wallaby, koala, wombat, emu, echidna, kookaburra, cockatoo, galah, magpie, penguin };
inline constexpr int kSpecies = 11;

// Two models of each, for the two postures: resting, and in the middle of a hop, a step or a wing beat.
std::vector<Model> make_models();
// make_fleet() adds them behind the vehicles; the part finds them there by name.
void add_models(std::vector<Model>& models);

// What the land is like where a group might live.
struct Habitat {
    double woods, dryness;
    double height;
    bool shore;  // sand by the sea
    double hour;
};
struct Group {
    Species species;
    int least, most;
};
// Who lives in such a place, by a number from 0 to 1; nobody if `least` is 0.
Group group_for(const Habitat& habitat, double roll);

class BushAnimals : public Part {
public:
    explicit BushAnimals(std::uint64_t seed) : seed_(seed), rng_(seed) {}
    const char* name() const override { return "bush animals"; }
    void step(Scene& scene) override;
    void heard(Scene& scene, int tag, const GroundQuestion& question, const Ground& ground) override;
    std::string summary() const override;
    std::size_t count() const { return animals_.size(); }

private:
    struct Animal {
        ThingId id;
        Species species;
        Spot at, from, to, home;
        double yaw;
        double rest;        // seconds until it does something
        double moving = 0;  // 0 at rest, else how far along the way, up to 1
        double takes = 1;   // seconds for the way
        bool asked = false;
        bool active = false;  // shows the posture of movement
        int changed = 0;      // the step in which its model was last ordered
        std::pair<int, int> cell{};
    };
    struct Waiting {
        Species species;
        std::pair<int, int> cell;
        Spot home;
    };

    void look_round(Scene& scene);
    void move(Scene& scene, Animal& animal);
    void show(Scene& scene, Animal& animal, bool active);

    std::uint64_t seed_;
    std::uint16_t first_model_ = 0;
    Rng rng_;
    std::map<int, Animal> animals_;  // by a number of our own, which is also the tag of their questions
    std::map<int, Waiting> waiting_;
    std::map<std::pair<int, int>, double> tried_;  // cells, and when they may be tried again
    int next_ = 1;
    int steps_ = 0;
};

}  // namespace wildlife
