// Sends what signs, banners and lecterns hold, once their blocks are in place, and reads it back.
#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "core/extras.hpp"
#include "net/bridge.hpp"
#include "net/per_chunk.hpp"
#include "net/wire.hpp"

// Whether the plugin is new enough for the messages below.
bool knows_extras(Bridge& bridge);

void send_extras(Bridge& bridge, std::span<const PlacedExtra> extras);

// Reads the same places back from the world and returns how many hold something else. Prints the first few.
std::size_t count_extra_differences(Bridge& bridge, std::span<const PlacedExtra> extras, PerChunk* by_chunk = nullptr);

namespace extras_wire {

inline constexpr std::size_t most_items = 512;  // in one message, set by the plugin

void write(wire::Writer& out, const PlacedExtra& extra);
// `present` is false if there is no sign, banner or lectern at that place.
struct Answer {
    PlacedExtra extra;
    bool present = false;
};
Answer read(wire::Reader& in);

}  // namespace extras_wire
