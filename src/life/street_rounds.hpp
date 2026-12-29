// Those who go round on foot along the footpaths: with a dog on a lead, on a beat, on horseback, or with a broom.
#pragma once

#include <string>
#include <vector>

#include "core/noise.hpp"
#include "life/part.hpp"

class StreetRounds {
public:
    enum class Sort : std::uint8_t { dog, police, mounted, cleaner };
    struct Member {
        ThingId id;
        double left, behind;  // from where the first of them walked before
        Spot at;
        bool walks = true;    // else it rides on another
        double yaw = 0;
    };
    struct Party {
        Sort sort{};
        std::vector<Member> members;
        int way = 0;
        double along = 0;
        int direction = 1;
        double pace = 1.2;
        Spot at;
        double yaw = 0;
        double pause = 0, waited = 0;
        double roomy = 1e9;       // blocks since the first of them left the last narrow way
        std::vector<Spot> trail;  // where the first of them has been, the latest last
        ThingId lead = 0;         // of a dog, in its owner's hand
        double lead_yaw = 0;
        int people = 1;
    };
    explicit StreetRounds(std::uint64_t seed) : rng_(seed) {}
    void step(Scene& scene, int room);  // for so many more people
    int people() const;
    int animals() const;
    const std::vector<Party>& parties() const { return parties_; }

private:
    void advance(Scene& scene, Party& party);
    void place(Scene& scene, Party& party, bool is_new) const;
    void look_for_more(Scene& scene, int room);
    void leave(Scene& scene, const Party& party) const;

    Rng rng_;
    std::vector<Party> parties_;
    long steps_ = 0;
};
