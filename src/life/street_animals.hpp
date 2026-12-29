// Animals in the streets of the real map, each where it belongs: pigeons in squares, gulls by the water, magpies and dogs without
// a lead in parks, cats in the yards of houses, and possums on the grass once it is dark.
#pragma once

#include <map>
#include <vector>

#include "core/noise.hpp"
#include "life/part.hpp"
#include "life/street_places.hpp"

class StreetAnimals {
public:
    struct Animal {
        ThingId id = 0;
        Spot at;
        float yaw = 0;
        double rest = 0;
        std::vector<Spot> way;
        bool flies = false;
        double height = 0;    // above the ground, while it flies
        double far = 0;       // how long its flight is
    };
    struct Flock {
        RegionKey region;
        std::size_t index = 0;
        Haunt::Sort sort{};
        Spot at;
        std::vector<Animal> animals;
        ThingId owner = 0;    // of a dog in a park
        Spot owner_at;
        bool here = false;
    };
    explicit StreetAnimals(std::uint64_t seed) : seed_(seed), rng_(seed) {}
    void meet(RegionKey region, const WorkPlan& plan);
    void step(Scene& scene, int room);  // for so many more people
    int count() const;
    int people() const;
    const std::vector<Flock>& flocks() const { return flocks_; }

private:
    void choose(Scene& scene, int room);
    void arrive(Scene& scene, Flock& flock, const Haunt& haunt);
    void leave(Scene& scene, Flock& flock) const;
    void live(Scene& scene, Flock& flock, const Haunt& haunt);
    void wander(const Haunt& haunt, Animal& animal, int steps);

    std::uint64_t seed_;
    Rng rng_;
    std::vector<Flock> flocks_;
    long steps_ = 0;
};
