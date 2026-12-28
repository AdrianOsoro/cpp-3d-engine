#pragma once

#include <cstdint>
#include <optional>

#include "core/world.hpp"
#include "country/arrival.hpp"
#include "net/bridge.hpp"

// A number that changes whenever any block of the region does.
std::uint64_t fingerprint(const World& world);

// Whether the server already holds exactly this version of the region (apart from what players changed since).
bool is_up_to_date(Bridge& bridge, const World& world);
// Whether any version of it arrived completely.
bool is_finished(Bridge& bridge, const World& world);

// Sends the region, marks which version it is, and makes `arrival`, if there is one, the place where players log in.
BuildResult build_region(Bridge& bridge, const World& world, const std::optional<Arrival>& arrival);
