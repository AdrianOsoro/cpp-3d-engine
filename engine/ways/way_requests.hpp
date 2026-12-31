// Ways for many at once, without a frame that takes long: whoever wants one asks, and gets it some steps later. In each step all threads together look at
// no more than so many places, however many have asked and however far they want to go. Whoever wants to go far gets the way over the cubes of a FarMap,
// and of it the first part cell by cell.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/base/jobs.hpp"
#include "engine/ways/far_map.hpp"
#include "engine/ways/way.hpp"

namespace engine {

enum class WayTicket : std::uint32_t {};

struct WayLimits {
    std::size_t places_in_a_step = 1024;  // of all searches together
    std::size_t at_once = 16;             // searches; the others wait in a row
    std::size_t places_for_one = 1 << 15;  // then it gives up, and its way leads as near as it came
    std::size_t cubes_for_one = 1 << 12;   // the same for the search over the cubes, in places where one comes into them
    float far = 64;                        // metres: from here on a way is a long one
    float worked_out = 48;                 // of a long way at least so much is worked out
};

class WayRequests {
public:
    explicit WayRequests(const WayLimits& limits = {});

    WayTicket ask(const Legs& legs, Place from, Place to);
    // Once in each step of the world, while nobody changes the land. The same requests give the same ways in the same steps, on any number of threads.
    void step(Jobs& jobs, const CellMap& map, const SolidTable& solids);
    // The way, once it is there; then the ticket is used up. A way without points: nobody can stand where it should begin.
    std::optional<Way> take(WayTicket ticket);
    // Whoever does not want it any more. No harm if it is gone already.
    void cancel(WayTicket ticket) { asked_.remove(ticket); }
    bool waits(WayTicket ticket) const {
        const Asked* const asked = asked_.find(ticket);
        return asked != nullptr && !asked->found;
    }
    std::size_t searching() const { return busy_; }
    std::size_t in_the_row() const { return row_.size(); }
    std::span<const FarMap> maps() const { return maps_; }  // one for each kind of legs that went far, for whoever measures

private:
    struct Asked {
        Legs legs;
        Place from, to;
        std::optional<Way> found;
    };
    struct Desk {  // where one search is made
        WayTicket ticket{};
        FarFinder far;
        std::optional<std::size_t> map;  // it still searches over the cubes of this one
        std::optional<float> beyond;     // what is left after the part that is worked out
        WayFinder finder;
        std::uint64_t revision = 0;  // of the land when it began
        int begun = 0;               // so many times: 0 is a free desk
        std::optional<Way> found;
    };
    void begin(Desk& desk, const Asked& asked, Ground& ground, std::size_t map) const;
    void work(Desk& desk, const Asked& asked, Ground& ground, std::size_t places) const;
    std::size_t map_for(const Legs& legs);
    void go_far(Jobs& jobs, const CellMap& map, const SolidTable& solids, std::size_t places);
    void choose_part(Desk& desk, const Asked& asked, Ground& ground) const;

    WayLimits limits_;
    Handles<WayTicket, Asked> asked_;
    std::deque<WayTicket> row_;
    std::vector<Desk> desks_;
    std::vector<FarMap> maps_;
    std::size_t busy_ = 0;
};

}  // namespace engine
