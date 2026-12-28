// Public transport as a part of the living world: buses, coaches, trains, trams, ferries, aircraft, those who wait for
// them and those who ride in them.
#pragma once

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "life/buses.hpp"
#include "life/guided.hpp"
#include "life/part.hpp"
#include "life/riders.hpp"
#include "life/stops.hpp"

namespace transit {

class Transit : public Part {
public:
    // Lines are found in the world as players come near; tests may leave that out and add their own.
    explicit Transit(std::uint64_t seed, bool explores = true) : seed_(stream_seed(seed, "transit")), explores_(explores), stops_(seed_), buses_(seed_) {}

    const char* name() const override { return "transit"; }
    void step(Scene& scene) override;
    int people() const override { return stops_.people(); }
    std::string summary() const override;

    // Before the first step.
    void add_line(std::function<GuidedLine(const Fleet&)> make, std::vector<LevelCrossing> crossings = {}) { own_.push_back({std::move(make), std::move(crossings)}); }

    const Stops& stops() const { return stops_; }
    const Buses& buses() const { return buses_; }
    const Guided* guided() const { return guided_ ? &*guided_ : nullptr; }
    const Riders& riders() const { return riders_; }

private:
    void explore(Scene& scene);

    std::uint64_t seed_;
    bool explores_;
    Stops stops_;
    Buses buses_;
    std::optional<Guided> guided_;
    Riders riders_;
    struct Own {
        std::function<GuidedLine(const Fleet&)> make;
        std::vector<LevelCrossing> crossings;
    };
    std::vector<Own> own_;
    std::set<RegionKey> seen_;
    std::set<std::pair<long, long>> known_;  // railways, by where they begin
};

}  // namespace transit
