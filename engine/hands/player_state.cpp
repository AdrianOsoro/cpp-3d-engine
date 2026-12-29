#include "engine/hands/player_state.hpp"

#include <bit>
#include <cmath>
#include <numbers>

namespace engine {

namespace {
constexpr std::uint8_t kVersion = 1;
constexpr double kFarthest = 30'000'000;  // metres. Beyond this a place cannot be right
}  // namespace

Bytes to_bytes(const PlayerState& state) {
    ByteWriter out;
    out.number(kVersion);
    for (const double value : {state.feet.x, state.feet.y, state.feet.z, state.yaw, state.pitch}) {
        out.number(std::bit_cast<std::uint64_t>(value));
    }
    out.number(static_cast<std::uint8_t>(state.flying));
    out.number(static_cast<std::uint8_t>(state.slot));
    for (const std::string& name : state.row) {
        out.text(name);
    }
    return out.take();
}

std::optional<PlayerState> player_state_from(ByteView bytes) try {
    ByteReader in(bytes);
    if (in.number<std::uint8_t>() != kVersion) {
        return std::nullopt;
    }
    PlayerState state;
    for (double* const value : {&state.feet.x, &state.feet.y, &state.feet.z, &state.yaw, &state.pitch}) {
        *value = std::bit_cast<double>(in.number<std::uint64_t>());
        if (!(std::abs(*value) <= kFarthest)) {  // not a number is refused too
            return std::nullopt;
        }
    }
    state.flying = in.number<std::uint8_t>() != 0;
    state.slot = in.number<std::uint8_t>();
    for (std::string& name : state.row) {
        name = in.text();
    }
    if (std::abs(state.pitch) > std::numbers::pi / 2 || state.slot >= kRow || in.left() != 0) {
        return std::nullopt;
    }
    return state;
} catch (const std::exception&) {  // cut short
    return std::nullopt;
}

}  // namespace engine
