// People at work and at rest in the streets of the real map: shops and cafes with those who serve and those who buy, tables on
// the footpath, vans with a queue, music, benches; and those who walk a dog or a beat. How many depends on the place and hour.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "life/part.hpp"
#include "life/street_alarm.hpp"
#include "life/street_animals.hpp"
#include "life/street_kerb.hpp"
#include "life/street_places.hpp"
#include "life/street_rounds.hpp"

// How full a place is at an hour, from 0 to 1. Closed is 0.
double how_full(Trade trade, double hour);
double how_full_outside(double hour);  // benches, music

class StreetLife : public Part {
public:
    explicit StreetLife(std::uint64_t seed) : seed_(seed), rng_(seed), rounds_(stream_seed(seed, "rounds")), animals_(stream_seed(seed, "animals")), alarm_(stream_seed(seed, "alarm")), kerb_(stream_seed(seed, "kerb")) {}
    const char* name() const override { return "street life"; }
    void step(Scene& scene) override;
    int people() const override;
    std::string summary() const override;

    enum class Sort : std::uint8_t { shop, table, pitch, music, bench };
    enum class Job : std::uint8_t { keeper, waiter, shopper, sitter, seller, queuer, busker, listener };
    struct Person {
        ThingId id = 0, seat = 0;  // a chair or a hidden seat that came with them
        Job job{};
        int slot = 0;              // which of the places for this job
        Spot at;
        float yaw = 0;
        double rest = 0;           // seconds until they do something else
        std::vector<Spot> way;     // still to walk
        float then = 0;            // where they look when they are there
        int eats = -1;             // at which place beside a van; -1 in the queue
    };
    struct Venue {
        RegionKey region;
        Sort sort{};
        std::size_t index = 0;     // in the plan's list of that sort
        Spot at;
        double busy = 0;
        std::size_t what = 0;      // the Trade, or the number of the vendor
        std::vector<ThingId> things;  // that stand there as long as it is open
        std::vector<Person> people;
        bool open = false;
    };
    const std::vector<Venue>& venues() const { return venues_; }
    const StreetRounds& rounds() const { return rounds_; }
    const StreetAnimals& animals() const { return animals_; }
    const StreetAlarm& alarm() const { return alarm_; }
    const StreetKerb& kerb() const { return kerb_; }

private:
    void meet(RegionKey region, const WorkPlan& plan);
    void choose(Scene& scene);
    void open(Scene& scene, Venue& venue);
    void close(Scene& scene, Venue& venue);
    void fill(Scene& scene, Venue& venue);
    void live(Scene& scene, Venue& venue);
    bool drop_lost(Scene& scene, Venue& venue);
    void leave(Scene& scene, const Person& person);
    void come(Scene& scene, Venue& venue, Job job, int slot, const Stand& stand, const char* chair);
    double fullness(const Venue& venue, double hour) const;
    bool walk(Scene& scene, Person& person, double pace) const;
    void stroll_inside(const WorkPlan::Shop& shop, Venue& venue, Person& person);
    const WorkPlan& plan(const Scene& scene, const Venue& venue) const { return *scene.network.work(venue.region); }
    std::uint16_t model(const Scene& scene, std::string_view name);
    ThingId put(Scene& scene, std::string_view name, const Spot& at, float yaw);

    std::uint64_t seed_;
    Rng rng_;
    StreetRounds rounds_;
    StreetAnimals animals_;
    StreetAlarm alarm_;
    StreetKerb kerb_;
    std::vector<Venue> venues_;
    std::map<RegionKey, bool> known_;
    std::map<std::string, std::uint16_t, std::less<>> models_;
    long steps_ = 0;
};
