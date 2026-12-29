// The player's place and row, to bytes and back, also from damaged bytes.
#include <limits>
#include <print>

#include "engine/hands/player_state.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

int main() {
    PlayerState state{.feet = {-546.5, 24.0625, -1090.5}, .yaw = 2.5, .pitch = -0.4, .flying = true, .slot = 8, .row = {"stone", "", "door[open=true]"}};
    const Bytes bytes = to_bytes(state);
    CHECK(player_state_from(bytes) == state && player_state_from(to_bytes({})) == PlayerState{});
    for (std::size_t length = 0; length < bytes.size(); ++length) {
        CHECK(!player_state_from(ByteView(bytes).first(length)));
    }
    Bytes other = bytes;
    other.push_back(0);
    CHECK(!player_state_from(other));
    other = bytes;
    other[0] = 200;  // of a newer game
    CHECK(!player_state_from(other));
    for (std::size_t i = 0; i < bytes.size(); ++i) {  // any damage gives a sensible state or none
        for (const int bit : {0, 3, 7}) {
            other = bytes;
            other[i] = static_cast<std::uint8_t>(other[i] ^ 1 << bit);
            if (const auto read = player_state_from(other)) {
                CHECK(read->slot < kRow && read->feet.x == read->feet.x);
            }
        }
    }
    state.feet.y = std::numeric_limits<double>::quiet_NaN();
    CHECK(!player_state_from(to_bytes(state)));
    state.feet.y = std::numeric_limits<double>::infinity();
    CHECK(!player_state_from(to_bytes(state)));
    std::println("the player's state is right");
}
