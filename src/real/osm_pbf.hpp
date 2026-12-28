// Reads OpenStreetMap's PBF files piece by piece: https://wiki.openstreetmap.org/wiki/PBF_Format. Who edited what is in
// those files too; it is passed over unread.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "real/geo.hpp"

namespace real::osm {

enum class Kind : std::uint8_t { node, way, relation };

struct Tag {
    std::string_view key, value;
};
struct Range {
    std::uint32_t from = 0, count = 0;
};
struct Node {
    std::int64_t id = 0;
    Degrees at{};
    Range tags;
};
struct WayData {
    std::int64_t id = 0;
    Range tags, refs;
};
struct Member {
    std::int64_t id = 0;
    Kind kind{};
    std::string_view role;
};
struct Relation {
    std::int64_t id = 0;
    Range tags, members;
};

// One piece of the file, about 8000 things. The texts point into `raw`.
struct Block {
    std::vector<std::uint8_t> raw;
    std::vector<Node> nodes;
    std::vector<WayData> ways;
    std::vector<Relation> relations;
    std::vector<Tag> tags;
    std::vector<std::int64_t> refs;
    std::vector<Member> members;
    std::vector<Metres> places;  // of the nodes, if asked for

    std::span<const Tag> tags_of(Range r) const { return std::span(tags).subspan(r.from, r.count); }
    std::span<const std::int64_t> refs_of(const WayData& w) const { return std::span(refs).subspan(w.refs.from, w.refs.count); }
    std::span<const Member> members_of(const Relation& r) const { return std::span(members).subspan(r.members.from, r.members.count); }
};

struct Wanted {
    bool nodes = true, ways = true, relations = true;
    bool places = false;  // work out Block::places
    int threads = 8;
    std::function<bool(Degrees)> keep = {};  // nodes elsewhere are passed over; without it all are kept
};

// Hands over every block that holds something wanted, in the order of the file, one at a time. Blocks are unpacked on several
// threads, a few ahead. Throws std::runtime_error on a damaged file and passes on what `use` throws.
void read_pbf(const std::filesystem::path& path, const Wanted& wanted, const std::function<void(const Block&)>& use);

// The south-west and north-east corner of what the file says it covers.
std::optional<std::array<Degrees, 2>> covered_by(const std::filesystem::path& path);

}  // namespace real::osm
