// OpenStreetMap: every way, area and point that reaches into the cut, with all its words but those about who wrote it down.
#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <unordered_map>
#include <unordered_set>

#include "engine/tools/smooth_street/cut/cut.hpp"
#include "real/geo.hpp"
#include "real/osm_pbf.hpp"

namespace street {

namespace {

using real::osm::Block;
using real::osm::Kind;
using real::osm::Range;

constexpr double kRound = 900;  // metres round the cut from which points of long ways are still known
constexpr std::int64_t kFromRelation = std::int64_t{1} << 52;  // so that no area has the number of a way

Words words_of(const Block& block, Range range) {
    Words out;
    for (const real::osm::Tag& tag : block.tags_of(range)) {
        if (!tag.key.starts_with("source") && !tag.key.starts_with("note") && !tag.key.starts_with("fixme") && tag.key != "created_by") {
            out.insert_or_assign(std::string(tag.key), std::string(tag.value));
        }
    }
    return out;
}
bool is_inside(Point p) { return p.x > kCutWest && p.x < kCutEast && p.z > kCutNorth && p.z < kCutSouth; }

// Joins ways end to end until each is closed. What does not close is left out.
std::vector<Line> rings_of(std::vector<Line> parts) {
    std::vector<Line> out;
    while (!parts.empty()) {
        Line ring = std::move(parts.back());
        parts.pop_back();
        bool grew = true;
        while (grew && ring.front() != ring.back()) {
            grew = false;
            for (std::size_t i = 0; i < parts.size() && !grew; ++i) {
                Line& next = parts[i];
                if (next.back() == ring.back()) {
                    std::ranges::reverse(next);
                }
                if (next.front() == ring.back()) {
                    ring.insert(ring.end(), next.begin() + 1, next.end());
                    parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(i));
                    grew = true;
                }
            }
        }
        if (ring.size() > 3 && ring.front() == ring.back()) {
            ring.pop_back();
            out.push_back(std::move(ring));
        }
    }
    return out;
}

double area_of(const Line& ring) {
    double twice = 0;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const Point a = ring[i], b = ring[(i + 1) % ring.size()];
        twice += a.x * b.z - b.x * a.z;
    }
    return std::abs(twice) / 2;
}

struct Area {
    std::int64_t id = 0;
    Words words;
    std::vector<std::int64_t> outer, inner;
};

}  // namespace

Point place_of(double lon, double lat) {
    // The city of cells is turned by 8 degrees, and its 0, 0 is the corner of the station. Here north is north, as the sun needs it, and 0, 0 is the middle of the crossing.
    constexpr double kTurned = real::kTurned * std::numbers::pi / 180, kCrossingX = 22, kCrossingZ = -32;
    const real::Metres at = real::Projection::to_blocks({lat, lon});
    const double x = at.x - kCrossingX, z = at.z - kCrossingZ;
    return {x * std::cos(kTurned) - z * std::sin(kTurned), x * std::sin(kTurned) + z * std::cos(kTurned)};
}

void cut_map(const std::filesystem::path& file, MapCut& to) {
    std::unordered_map<std::int64_t, Point> points;  // only looked up, never looped over
    std::unordered_map<std::int64_t, Line> ways;
    std::vector<Area> areas;
    const auto near = [](real::Degrees at) {
        const Point p = place_of(at.lon, at.lat);
        return p.x > kCutWest - kRound && p.x < kCutEast + kRound && p.z > kCutNorth - kRound && p.z < kCutSouth + kRound;
    };
    real::osm::read_pbf(file, {.ways = false, .relations = false, .keep = near}, [&](const Block& block) {
        for (const real::osm::Node& node : block.nodes) {
            const Point at = place_of(node.at.lon, node.at.lat);
            points.emplace(node.id, at);
            if (node.tags.count > 0 && is_inside(at)) {
                to.things.push_back({.id = node.id, .words = words_of(block, node.tags), .line = {at}, .holes = {}});
            }
        }
    });
    real::osm::read_pbf(file, {.nodes = false, .relations = false}, [&](const Block& block) {
        for (const real::osm::WayData& way : block.ways) {
            Line line;
            const auto refs = block.refs_of(way);
            for (const std::int64_t ref : refs) {
                if (const auto found = points.find(ref); found != points.end()) {
                    line.push_back(found->second);
                }
            }
            if (line.size() < 2 || std::ranges::none_of(line, is_inside)) {
                continue;
            }
            ways.emplace(way.id, line);
            if (way.tags.count > 0) {
                const bool closed = refs.size() > 3 && refs.front() == refs.back() && line.size() == refs.size();
                if (closed) {
                    line.pop_back();
                }
                to.things.push_back({.id = way.id, .closed = closed, .words = words_of(block, way.tags), .line = std::move(line), .holes = {}});
            }
        }
    });
    real::osm::read_pbf(file, {.nodes = false, .ways = false}, [&](const Block& block) {
        for (const real::osm::Relation& relation : block.relations) {
            Words words = words_of(block, relation.tags);
            const auto type = words.find("type");
            if (type == words.end() || type->second != "multipolygon") {
                continue;
            }
            Area area{.id = relation.id, .words = std::move(words), .outer = {}, .inner = {}};
            bool known = true;
            for (const real::osm::Member& member : block.members_of(relation)) {
                if (member.kind == Kind::way) {
                    known = known && ways.contains(member.id);
                    (member.role == "inner" ? area.inner : area.outer).push_back(member.id);
                }
            }
            if (known) {
                areas.push_back(std::move(area));
            }
        }
    });
    const auto rings = [&](const std::vector<std::int64_t>& ids) {
        std::vector<Line> parts;
        std::ranges::transform(ids, std::back_inserter(parts), [&](std::int64_t id) { return ways.at(id); });
        return rings_of(std::move(parts));
    };
    for (const Area& area : areas) {
        std::vector<Line> outer = rings(area.outer);
        std::ranges::stable_sort(outer, [](const Line& a, const Line& b) { return area_of(a) > area_of(b); });
        for (std::size_t i = 0; i < outer.size(); ++i) {  // the holes are all of the largest: none here has two that need them
            to.things.push_back({.id = kFromRelation + area.id, .closed = true, .words = area.words, .line = outer[i], .holes = i == 0 ? rings(area.inner) : std::vector<Line>{}});
        }
    }
}

}  // namespace street
