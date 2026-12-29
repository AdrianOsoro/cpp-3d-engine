#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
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
    std::vector<std::uint64_t> chunks;       // the mark of each chunk, row by row: changes with its blocks and what is written there
    std::vector<std::uint64_t> blocks_only;  // the same without what is written: an older plugin cannot hold that
    std::uint64_t fingerprint = 0;           // of all marks together
};
Contents contents_of(const World& world);

// Whether the marks of all chunks there together give this fingerprint. `bottom` is the lowest height of the region as it was built.
bool has_marks(Bridge& bridge, int region_x, int region_z, int bottom, std::uint64_t fingerprint);
// Whether the server already holds exactly this version of the region (apart from what players changed since).
bool is_up_to_date(Bridge& bridge, const World& world);
bool is_up_to_date(Bridge& bridge, const World& world, const Contents& contents);
// Whether any version of it arrived completely.
bool is_finished(Bridge& bridge, const World& world);

// What an earlier run says it finished there.
struct Built {
    std::uint64_t fingerprint = 0;
    int bottom = 0, top = 0;
};
// Which chunks to send so that the server holds this version: none if it does, and otherwise only those that differ, but
// that only if the marks prove that the region is still what was finished. In any doubt it is all of them.
std::vector<int> outdated_chunks(Bridge& bridge, const World& world, const Contents& contents, const std::optional<Built>& built);

// Until December 2026 every chunk carried the same mark, made from the whole region. Whether the server holds exactly this
// version with those marks; if so, they are replaced by the present ones, and no other block is touched.
bool takes_over_old_marks(Bridge& bridge, const World& world, const Contents& contents);

// Sends the region, marks which version it is, and makes `arrival`, if there is one, the place where players log in.
// `before` are the heights of an earlier version of the region, if it had others: what is left outside the new ones goes.
struct Heights {
    int bottom = 0, top = 0;
};
BuildResult build_region(Bridge& bridge, const World& world, const std::optional<Arrival>& arrival, const std::optional<Heights>& before = std::nullopt);
BuildResult build_region(Bridge& bridge, const World& world, const Contents& contents, const std::optional<Arrival>& arrival, const std::optional<Heights>& before = std::nullopt);
// The same for some of its chunks. The others must be right already.
BuildResult build_region(Bridge& bridge, const World& world, const Contents& contents, const std::optional<Arrival>& arrival, const std::optional<Heights>& before, std::span<const int> chunks);

// Every block and every word read back. A mark says what a chunk was built as, not what it is now: where the mark is right
// and blocks differ, they changed after they were sent. That may be a player's house, but also sand that fell or a fault of
// the plugin, so whoever checks a world without players must not let it pass.
struct ReadBack {
    std::size_t blocks = 0, words = 0;  // that differ
    std::size_t changed_since = 0;      // how many of both lie in chunks with the right mark
};
ReadBack read_back(Bridge& bridge, const World& world);
