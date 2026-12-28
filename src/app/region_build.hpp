#pragma once

#include <cstdint>

#include "country/atlas.hpp"
#include "core/world.hpp"
#include "net/bridge.hpp"

// A number that changes whenever any block of the region does, or anything written on one.
std::uint64_t fingerprint(const World& world);

// Whether the server already holds exactly this version of the region (apart from what players changed since).
bool is_up_to_date(Bridge& bridge, const World& world);
// Whether any version of it arrived completely.
bool is_finished(Bridge& bridge, const World& world);

// Sends the region, marks which version it is, and makes it the place where players arrive when they log in.
BuildResult build_region(Bridge& bridge, const World& world, const Atlas& atlas);
