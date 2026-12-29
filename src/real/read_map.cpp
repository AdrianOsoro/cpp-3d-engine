// Reads the map file into the tiles' own structs, and joins what the map keeps in pieces.
#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include "real/import.hpp"

namespace real {
namespace {

constexpr std::size_t kMostProblems = 100;

struct Point {  // in centimetres: half the size of two doubles, and there are tens of millions
    std::int32_t x, z;
};
Metres place_of(Point p) { return {p.x / 100.0, p.z / 100.0}; }

class Points {
public:
    void add(std::int64_t id, Metres at) {
        sorted_ = sorted_ && (ids_.empty() || ids_.back() < id);
        ids_.push_back(id);
        points_.push_back({static_cast<std::int32_t>(std::lround(at.x * 100)), static_cast<std::int32_t>(std::lround(at.z * 100))});
    }
    const Point* find(std::int64_t id) const {
        if (!sorted_) {
            throw std::runtime_error("the map's nodes are not in order");
        }
        const auto found = std::ranges::lower_bound(ids_, id);
        return found != ids_.end() && *found == id ? &points_[static_cast<std::size_t>(found - ids_.begin())] : nullptr;
    }

private:
    // Tens of millions: a vector would hold them twice while it grows.
    std::deque<std::int64_t> ids_;
    std::deque<Point> points_;
    bool sorted_ = true;
};

// A relation keeps its tags as text of its own, since the block it came from is gone by the time its ways are read.
struct Assembly {
    std::int64_t id = 0;
    std::vector<std::pair<std::string, std::string>> tags;
    std::vector<std::pair<std::int64_t, bool>> members;  // the way, and whether it is a hole's edge
};

struct RuleDraft {
    std::vector<std::int64_t> from, to;
    std::int64_t node = 0;
    bool only = false;
};

// Tells whether a relation and its outer way describe the same thing twice.
int sort_of(const Tags& tags) {
    if (building_from(tags, 100)) {
        return 1000;
    }
    const auto area = area_from(tags);
    return area ? static_cast<int>(area->kind) : -1;
}

class MapReader {
public:
    MapReader(const ImportOptions& options, MapData& map) : options_(options), map_(map) {}

    void run() {
        osm::Wanted first{false, false, true, false, options_.threads, {}};
        osm::read_pbf(options_.osm, first, [&](const osm::Block& block) {
            for (const osm::Relation& r : block.relations) {
                relation(block, r);
            }
        });
        for (const Assembly& a : assemblies_) {
            for (const auto& [way, hole] : a.members) {
                pieces_.try_emplace(way);
            }
        }
        for (const std::int64_t way : border_) {
            pieces_.try_emplace(way);
        }
        osm::Wanted second{true, true, false, true, options_.threads, {}};
        if (!options_.round.empty()) {
            second.keep = [&](Degrees at) { return inside(options_.round, {at.lon, -at.lat}); };
        }
        osm::read_pbf(options_.osm, second, [&](const osm::Block& block) {
            for (std::size_t i = 0; i < block.nodes.size(); ++i) {
                node(block, block.nodes[i], block.places[i]);
            }
            for (const osm::WayData& w : block.ways) {
                way(block, w);
            }
        });
        for (const Assembly& a : assemblies_) {
            assemble(a);
        }
        std::vector<Piece> border;
        for (const std::int64_t way : border_) {
            border.push_back(pieces_.at(way));
        }
        int open = 0;
        map_.state = join_rings(std::move(border), open);
        if (!options_.state.empty() && (map_.state.empty() || open > 0)) {
            throw std::runtime_error("the border of " + options_.state + " is not whole in " + options_.osm.string());
        }
        map_.coasts = join_lines(std::move(coast_));
        for (const RuleDraft& rule : drafts_) {
            if (const Point* at = points_.find(rule.node)) {
                for (const std::int64_t from : rule.from) {
                    for (const std::int64_t to : rule.to) {
                        map_.rules.push_back({from, rule.node, to, rule.only});
                        map_.rule_places.push_back(place_of(*at));
                    }
                }
            }
        }
    }

private:
    void relation(const osm::Block& block, const osm::Relation& r) {
        const Tags tags(block.tags_of(r.tags));
        const auto type = tags["type"];
        const auto members = block.members_of(r);
        if (type == "restriction") {
            const auto word = tags["restriction"];
            RuleDraft rule;
            rule.only = word.starts_with("only_");
            bool by_way = false;
            for (const osm::Member& m : members) {
                if (m.role == "via") {
                    by_way = by_way || m.kind != osm::Kind::node;
                    rule.node = m.id;
                } else if (m.kind == osm::Kind::way && m.role == "from") {
                    rule.from.push_back(m.id);
                } else if (m.kind == osm::Kind::way && m.role == "to") {
                    rule.to.push_back(m.id);
                }
            }
            if ((rule.only || word.starts_with("no_")) && !by_way && rule.node != 0) {
                drafts_.push_back(std::move(rule));
            } else {
                ++map_.count["turn rules over more than one junction or for some vehicles only, left out"];
            }
            return;
        }
        if (!options_.state.empty() && tags.is("boundary", "administrative") && tags.is("admin_level", "4") && tags.is("name", options_.state)) {
            for (const osm::Member& m : members) {
                if (m.kind == osm::Kind::way && m.role != "inner") {
                    border_.push_back(m.id);
                }
            }
            return;
        }
        if (type != "multipolygon" && !(type == "boundary" && tags.is("boundary", "national_park"))) {
            return;
        }
        const int sort = sort_of(tags);
        if (sort < 0) {
            return;
        }
        Assembly a;
        a.id = r.id;
        for (const osm::Tag& tag : block.tags_of(r.tags)) {
            a.tags.emplace_back(tag.key, tag.value);
        }
        for (const osm::Member& m : members) {
            if (m.kind == osm::Kind::way) {
                a.members.emplace_back(m.id, m.role == "inner");
                if (m.role != "inner") {
                    outer_of_[m.id] = sort;
                }
            }
        }
        assemblies_.push_back(std::move(a));
    }

    void node(const osm::Block& block, const osm::Node& n, Metres exact) {
        points_.add(n.id, exact);
        if (n.tags.count == 0) {
            return;
        }
        const Metres at{std::round(exact.x * 100) / 100, std::round(exact.z * 100) / 100};
        const Tags tags(block.tags_of(n.tags));
        if (auto spot = spot_from(tags)) {
            spot->id = n.id, spot->at = at;
            map_.spots.push_back(std::move(*spot));
        } else if (auto place = nameless_from(tags)) {
            place->id = n.id, place->at = at;
            map_.nameless.push_back(std::move(*place));
        }
        if (auto pole = pole_from(tags)) {
            pole->id = n.id, pole->at = at;
            map_.poles.push_back(*pole);
        }
        if (const auto number = tags["addr:housenumber"]; !number.empty()) {
            map_.addresses.push_back({at, plain_text(number), plain_text(tags["addr:street"])});
        }
    }

    void way(const osm::Block& block, const osm::WayData& w) {
        const auto piece = pieces_.find(w.id);
        if (piece == pieces_.end() && w.tags.count == 0) {
            return;
        }
        const Tags tags(block.tags_of(w.tags));
        // Where the file cuts a way off, the longest run of known points stays.
        Piece run, best;
        for (const std::int64_t ref : block.refs_of(w)) {
            if (const Point* p = points_.find(ref)) {
                if (run.nodes.empty() || run.nodes.back() != ref) {
                    run.nodes.push_back(ref);
                    run.points.push_back(place_of(*p));
                }
            } else {
                best = run.nodes.size() > best.nodes.size() ? run : best;
                run = {};
            }
        }
        const bool whole = best.nodes.empty();
        best = run.nodes.size() > best.nodes.size() ? std::move(run) : std::move(best);
        if (best.nodes.size() < 2) {
            return;
        }
        if (piece != pieces_.end() && whole) {
            piece->second = best;
        }
        if (tags.empty()) {
            return;
        }
        if (tags.is("natural", "coastline")) {
            coast_.push_back(best);
        }
        if (auto line = line_from(tags)) {  // beside whatever else it is: a fenced paddock is an area too
            line->id = w.id, line->points = best.points;
            map_.lines.push_back(std::move(*line));
        }
        const bool closed = whole && best.nodes.size() > 3 && best.nodes.front() == best.nodes.back();
        WayGaps gaps;
        if (auto road = way_from(tags, gaps); road && !(closed && road->kind == WayKind::pier)) {
            road->id = w.id;
            if (runs_backwards(tags)) {
                std::ranges::reverse(best.nodes);
                std::ranges::reverse(best.points);
            }
            road->points = std::move(best.points), road->nodes = std::move(best.nodes);
            map_.ways.push_back(std::move(*road));
            map_.gaps.push_back(gaps);
            return;
        }
        if (tags.is("natural", "tree_row")) {
            constexpr double kApart = 8;
            const double all = length_of(best.points);
            int i = 0;
            for (double at = 0; at <= all && i < 1000; at += kApart, ++i) {
                const Metres p = along(best.points, at);
                map_.spots.push_back({kTreeRow + w.id * 1000 + i, SpotKind::tree, {std::round(p.x * 100) / 100, std::round(p.z * 100) / 100}, {}, plain_text(tags["species"]), static_cast<float>(metres_in(tags["height"]))});
            }
            return;
        }
        if (const auto word = tags["waterway"]; !word.empty() && (tags["tunnel"].empty() || tags.is("tunnel", "no")) && tags["disused"].empty() && tags["abandoned"].empty()) {
            const float usual = word == "river" ? 12.0f : word == "canal" ? 6.0f : word == "stream" ? 2.5f : word == "drain" ? 2.0f : word == "ditch" ? 1.2f : 0.0f;
            if (usual > 0) {
                Way stream;
                stream.id = w.id, stream.name = plain_text(tags["name"]), stream.points = std::move(best.points);
                const auto width = static_cast<float>(metres_in(tags["width"]));
                stream.width = width > 0.5f && width < 200 ? width : usual;
                map_.streams.push_back(std::move(stream));
                return;
            }
        }
        if (closed) {
            const auto twice = outer_of_.find(w.id);
            const int sort = sort_of(tags);
            best.points.pop_back();
            if (twice == outer_of_.end() || twice->second != sort) {
                add_outline(tags, {std::move(best.points), {}}, w.id, kFromWay + w.id);
            } else {
                ++map_.count["outlines given by a way and its relation, taken once"];
            }
        } else if (const int sort = sort_of(tags); sort >= 0 && !whole) {
            ++map_.count["outlines cut off by the edge of the file"];
        }
    }

    void add_outline(const Tags& tags, Outline outline, std::int64_t id, std::int64_t spot_id) {
        const double area = area_of(outline);
        if (area < 0.5) {
            ++map_.count["outlines without an inside"];
            return;
        }
        if (auto spot = spot_from(tags); spot && spot->kind != SpotKind::crossing) {
            const Metres at = centre_of(outline.outer);
            spot->id = spot_id, spot->at = {std::round(at.x * 100) / 100, std::round(at.z * 100) / 100};
            map_.spots.push_back(std::move(*spot));
        } else if (auto place = nameless_from(tags); place && !spot) {
            const Metres at = centre_of(outline.outer);
            place->id = spot_id, place->at = {std::round(at.x * 100) / 100, std::round(at.z * 100) / 100};
            map_.nameless.push_back(std::move(*place));
        }
        if (auto building = building_from(tags, area)) {
            building->id = id, building->outline = std::move(outline);
            map_.buildings.push_back(std::move(*building));
        } else if (auto ground = area_from(tags)) {
            ground->id = id, ground->outline = std::move(outline);
            if (auto detail = growth_of(tags, ground->kind); !detail.empty()) {
                map_.notes.push_back({id, std::move(detail)});
            }
            map_.areas.push_back(std::move(*ground));
        }
    }

    void assemble(const Assembly& a) {
        std::vector<osm::Tag> views;
        for (const auto& [key, value] : a.tags) {
            views.push_back({key, value});
        }
        const Tags tags(views);
        std::vector<Piece> outer, inner;
        int missing = 0;
        for (const auto& [way, hole] : a.members) {
            const Piece& piece = pieces_.at(way);
            missing += piece.nodes.empty();
            if (!piece.nodes.empty()) {
                (hole ? inner : outer).push_back(piece);
            }
        }
        if (outer.empty() && missing > 0) {
            return;  // it lies elsewhere
        }
        int open = 0;
        auto rings = join_rings(std::move(outer), open);
        auto holes = join_rings(std::move(inner), open);
        if (open > 0) {
            ++map_.count[missing > 0 ? "relations cut off by the edge of the file" : "relations with rings that do not close"];
            if (missing == 0) {
                map_.problem("relation " + std::to_string(a.id) + ": " + std::to_string(open) + " ring(s) do not close, left out");
            }
        }
        // Relations made without roles: a ring within another is a hole.
        std::vector<Outline> outlines;
        std::ranges::stable_sort(rings, std::greater{}, [](const Line& ring) { return std::abs(signed_area(ring)); });
        for (Line& ring : rings) {
            const auto round = std::ranges::find_if(outlines, [&](const Outline& o) { return inside(o, ring.front()) && inside(o, ring[ring.size() / 2]); });
            if (round != outlines.end()) {
                round->holes.push_back(std::move(ring));
            } else {
                outlines.push_back({std::move(ring), {}});
            }
        }
        for (Line& hole : holes) {
            const Metres inner_place = centre_of(hole);
            const auto round = std::ranges::find_if(outlines, [&](const Outline& o) { return inside(o.outer, hole.front()) || inside(o.outer, inner_place); });
            if (round != outlines.end()) {
                round->holes.push_back(std::move(hole));
            } else {
                ++map_.count["holes outside their outline, left out"];
            }
        }
        for (std::size_t i = 0; i < outlines.size(); ++i) {
            const std::int64_t id = -a.id - static_cast<std::int64_t>(i) * kNextPiece;
            // A thing of several pieces is one place: only the largest gets the spot.
            const auto spots = map_.spots.size();
            add_outline(tags, std::move(outlines[i]), id, id);
            if (i > 0) {
                map_.spots.resize(spots);
            }
        }
    }

    const ImportOptions& options_;
    MapData& map_;
    Points points_;
    std::vector<Assembly> assemblies_;
    std::unordered_map<std::int64_t, Piece> pieces_;
    std::unordered_map<std::int64_t, int> outer_of_;
    std::vector<std::int64_t> border_;
    std::vector<Piece> coast_;
    std::vector<RuleDraft> drafts_;
};

}  // namespace

void MapData::problem(std::string what) {
    if (problems.size() < kMostProblems) {
        problems.push_back(std::move(what));
    }
}

MapData read_map(const ImportOptions& options) {
    MapData map;
    const auto covered = options.window ? options.window : osm::covered_by(options.osm);
    if (!covered) {
        throw std::runtime_error(options.osm.string() + " does not say what it covers: give a window");
    }
    map.window = *covered;
    if (!options.round.empty()) {
        // Room for a whole state at once: what is not used costs nothing, but a vector that grows holds everything twice.
        map.buildings.reserve(2'000'000), map.ways.reserve(1'500'000), map.gaps.reserve(1'500'000), map.spots.reserve(2'500'000);
        map.areas.reserve(1'000'000), map.addresses.reserve(5'000'000);
    }
    MapReader(options, map).run();
    return map;
}

}  // namespace real
