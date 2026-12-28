// Which windows are lit at which hour. The world is built with every lamp burning. At night some of the lamps behind
// windows are shown as switched off, to each player for themselves: no block of the world changes, the player's own
// game works out the light, and by day everything is as it was built. A room is one message of a few blocks.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "life/senses.hpp"

namespace sense {

enum class Room : std::uint8_t { home, work, shop };

// Does a lamp burn in this room at this hour? `room` is a hash that belongs to the room.
bool is_lit(Room use, std::uint64_t room, double hour);

struct WindowLamp {
    sense::Cell at;
    Room use = Room::home;
    std::uint64_t room = 0;
    std::uint8_t look = 0;  // which of the names below it takes when it is off
};
extern const std::vector<std::string> kUnlit;

using Census = std::map<sense::ChunkKey, sense::Found>;

// The lamps of a chunk that shine through a window. Lamps outdoors, in tunnels and in halls are never among them.
std::vector<WindowLamp> lamps_behind_windows(const Census& census, sense::ChunkKey chunk, std::uint64_t seed);

// What one player is shown.
class Windows {
public:
    static constexpr double kReach = 88, kForget = 104;  // blocks; beyond the second everything is shown as it is
    static constexpr double kAwake = 9;                  // people switch the light on where they are
    static constexpr std::size_t kAtOnce = 48;           // blocks changed in one step

    // Looks at a part of the lamps in each step, so that all are looked at once in a second or two.
    void step(const std::string& player, const sense::Place& eye, double hour, long step, const std::map<sense::ChunkKey, std::vector<WindowLamp>>& lamps, std::vector<sense::Look>& out);
    std::size_t dark() const { return off_.size(); }

private:
    std::map<sense::Cell, std::uint8_t> off_;
};

}  // namespace sense
