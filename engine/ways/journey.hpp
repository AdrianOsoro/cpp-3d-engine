// Someone who wants to get somewhere: asks for a way, walks it, looks whether it still holds when the land has changed, and asks again when not, or when
// something stands in the way. Of a long way it knows only the next part, and asks for the one after that in time. One for each creature that is on its way.
#pragma once

#include <cstddef>
#include <cstdint>

#include "engine/ways/way_requests.hpp"

namespace engine {

class Journey {
public:
    enum class State : std::uint8_t { looking, going, arrived, cannot };

    Journey() = default;  // is there already
    Journey(const Legs& legs, Place to) : legs_(legs), to_(to), state_(State::looking) {}

    // In each step of the world: what its legs have to do now. After requests.step().
    Wishes step(WayRequests& requests, Ground& ground, const Walker& walker);
    // Whoever stops earlier says so, or a search goes on for nobody.
    void end(WayRequests& requests);

    State state() const { return state_; }
    Place to() const { return to_; }
    const Way& way() const { return way_; }  // for whoever shows what it thinks
    std::size_t next() const { return on_.next; }
    int times_asked() const { return asked_; }

private:
    void ask(WayRequests& requests, Place from);
    void look_ahead(WayRequests& requests, const Walker& walker);
    bool still_holds(Ground& ground);

    Legs legs_;
    Place to_{};
    State state_ = State::arrived;
    WayTicket ticket_{};
    Way way_;
    OnTheWay on_;
    std::uint64_t revision_ = 0;  // of the land, as it was when the way was made
    std::size_t looked_ = 0;      // up to this point the way was seen to hold in the land as it is now
    std::uint64_t looked_in_ = 0;
    int asked_ = 0, in_vain_ = 0;
};

}  // namespace engine
