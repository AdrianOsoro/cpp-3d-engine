// Where the player stands and what they hold, as bytes for a saved game. Kinds are kept by name, because a number means
// something else each time the game runs.
#pragma once

#include <array>
#include <optional>
#include <string>

#include "engine/base/bytes.hpp"
#include "engine/base/maths.hpp"
#include "engine/hands/hands.hpp"

namespace engine {

struct PlayerState {
    Place feet;
    double yaw = 0, pitch = 0;
    bool flying = false;
    std::size_t slot = 0;
    std::array<std::string, kRow> row{};  // empty: nothing there
    friend bool operator==(const PlayerState&, const PlayerState&) = default;
};

Bytes to_bytes(const PlayerState& state);
std::optional<PlayerState> player_state_from(ByteView bytes);  // nothing if it makes no sense, or is of a newer kind

}  // namespace engine
