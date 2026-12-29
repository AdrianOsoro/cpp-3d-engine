#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "core/extras.hpp"
#include "core/world.hpp"
#include "country/arrival.hpp"
#include "net/bridge.hpp"

// A number that changes whenever any block of the region does, or anything written on one.
std::uint64_t fingerprint(const World& world);

// What the functions below need to know of a region besides its blocks. Going through them all takes a while, so it is done once.
struct Contents {
    std::vector<PlacedExtra> extras;
    std::uint64_t blocks_only = 0;  // the fingerprint without what is written: an older plugin cannot hold that
    std::uint64_t fingerprint = 0;
};
Contents contents_of(const World& world);

// Whether every chunk there carries this fingerprint. `bottom` is the lowest height of the region as it was built.
bool has_marks(Bridge& bridge, int region_x, int region_z, int bottom, std::uint64_t fingerprint);
// Whether the server already holds exactly this version of the region (apart from what players changed since).
bool is_up_to_date(Bridge& bridge, const World& world);
bool is_up_to_date(Bridge& bridge, const World& world, const Contents& contents);
// Whether any version of it arrived completely.
bool is_finished(Bridge& bridge, const World& world);

// Sends the region, marks which version it is, and makes `arrival`, if there is one, the place where players log in.
// `before` are the heights of an earlier version of the region, if it had others: what is left outside the new ones goes.
struct Heights {
    int bottom = 0, top = 0;
};
BuildResult build_region(Bridge& bridge, const World& world, const std::optional<Arrival>& arrival, const std::optional<Heights>& before = std::nullopt);
BuildResult build_region(Bridge& bridge, const World& world, const Contents& contents, const std::optional<Arrival>& arrival, const std::optional<Heights>& before = std::nullopt);
