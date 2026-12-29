// Finds the racecourses, circuits and zoo enclosures of Victoria in the open map (OpenStreetMap, ODbL); the tiles leave them out.
#include "real/racing_and_zoos.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "real/airfields.hpp"
#include "real/osm_pbf.hpp"
#include "real/shapes.hpp"

namespace real {

namespace {

bool in_victoria(Degrees d) { return d.lat > -39.3 && d.lat < -33.9 && d.lon > 140.9 && d.lon < 150.1; }

struct Tags {
    std::string leisure, highway, sport, zoo, attraction, surface, species, name;
    bool area = false, gone = false, building = false;
    double width = 0;
};
Tags read(std::span<const osm::Tag> tags) {
    Tags out;
    const std::map<std::string_view, std::string*> texts{{"leisure", &out.leisure}, {"highway", &out.highway}, {"sport", &out.sport}, {"zoo", &out.zoo}, {"attraction", &out.attraction}, {"surface", &out.surface}, {"species:en", &out.species}, {"name", &out.name}};
    for (const osm::Tag& t : tags) {
        if (const auto known = texts.find(t.key); known != texts.end()) {
            *known->second = t.value;
        } else if (t.key == "area") {
            out.area = t.value == "yes";
        } else if (t.key == "building") {
            out.building = t.value != "no";
        } else if (t.key == "width") {
            std::from_chars(t.value.data(), t.value.data() + t.value.size(), out.width);
        } else if (t.key == "abandoned" || t.key == "disused" || t.key == "proposed" || t.key == "tunnel") {
            out.gone = t.value != "no";
        }
    }
    return out;
}
bool for_horses(const Tags& t) { return t.leisure == "track" && (t.sport.contains("horse_rac") || t.sport.contains("harness")); }
bool of_earth(const std::string& surface) { return surface == "dirt" || surface == "unpaved" || surface == "ground" || surface == "sand" || surface == "clay" || surface == "gravel" || surface == "earth" || surface == "compacted"; }

struct Found {
    std::int64_t id = 0;
    int part = 0;  // of one relation: its outer edge first
    AirStrip strip;
    std::vector<std::vector<std::int64_t>> refs;  // of a line one, of an area's edge the pieces to be joined
};

}  // namespace

std::size_t write_grounds(const std::filesystem::path& map, const std::filesystem::path& tiles) {
    struct Edge {
        std::int64_t relation;
        bool outer, earth;
    };
    std::unordered_multimap<std::int64_t, Edge> edges;  // by the way that is a piece of it
    osm::read_pbf(map, {.nodes = false, .ways = false, .relations = true, .places = false, .threads = 4, .keep = {}}, [&](const osm::Block& b) {
        for (const osm::Relation& r : b.relations) {
            if (const Tags t = read(b.tags_of(r.tags)); for_horses(t) && !t.gone) {
                for (const osm::Member& m : b.members_of(r)) {
                    if (m.kind == osm::Kind::way) {
                        edges.emplace(m.id, Edge{r.id, m.role != "inner", of_earth(t.surface)});
                    }
                }
            }
        }
    });
    std::vector<Found> all;
    std::map<std::pair<std::int64_t, bool>, Found> areas;
    std::unordered_map<std::int64_t, Metres> places;
    const auto keep = [&](const std::vector<std::int64_t>& refs) {
        for (const std::int64_t n : refs) {
            places.emplace(n, Metres{NAN, NAN});
        }
    };
    osm::read_pbf(map, {.nodes = false, .ways = true, .relations = false, .places = false, .threads = 4, .keep = {}}, [&](const osm::Block& b) {
        for (const osm::WayData& w : b.ways) {
            std::vector<std::int64_t> refs;
            refs.assign_range(b.refs_of(w));
            const auto [first, last] = edges.equal_range(w.id);
            for (auto e = first; e != last; ++e) {
                Found& f = areas[{e->second.relation, !e->second.outer}];
                f.id = e->second.relation, f.part = e->second.outer ? 0 : 1;
                f.strip = {e->second.outer ? StripKind::turf : StripKind::turf_hole, "", 0, e->second.earth, {}};
                f.refs.push_back(refs);
                keep(refs);
            }
            const Tags t = read(b.tags_of(w.tags));
            const bool closed = refs.size() > 3 && refs.front() == refs.back();
            if (t.gone || t.building || first != last) {
                continue;
            }
            Found f{.id = w.id, .part = 0, .strip = {}, .refs = {refs}};
            f.strip.width = static_cast<int>(std::lround(t.width));
            f.strip.grass = of_earth(t.surface);
            if (t.highway == "raceway" && !t.area) {
                f.strip.kind = StripKind::circuit;
            } else if (for_horses(t)) {
                f.strip.kind = t.area && closed ? StripKind::turf : StripKind::gallop;
            } else if (closed && (t.zoo == "enclosure" || t.zoo == "aviary" || t.attraction == "animal")) {
                f.strip.kind = StripKind::enclosure;
                f.strip.ref = !t.species.empty() ? t.species : t.name;
                if (t.zoo == "aviary") {
                    f.strip.ref = t.name.empty() ? "aviary" : t.name;
                }
                std::ranges::replace(f.strip.ref, '_', ' ');
                std::erase_if(f.strip.ref, [](char c) { return c == '|' || static_cast<unsigned char>(c) < ' '; });
            } else {
                continue;
            }
            keep(refs);
            all.push_back(std::move(f));
        }
    });
    osm::read_pbf(map, {.nodes = true, .ways = false, .relations = false, .places = false, .threads = 4, .keep = in_victoria}, [&](const osm::Block& b) {
        for (const osm::Node& n : b.nodes) {
            if (const auto at = places.find(n.id); at != places.end()) {
                at->second = Projection::to_blocks(n.at);
            }
        }
    });
    for (auto& [key, area] : areas) {
        all.push_back(std::move(area));
    }
    std::ranges::sort(all, {}, [](const Found& f) { return std::pair{f.id, f.part}; });
    std::vector<AirStrip> strips;
    for (Found& f : all) {
        const auto line_of = [&](const std::vector<std::int64_t>& refs) {
            Line line;
            for (const std::int64_t n : refs) {
                if (const Metres p = places.at(n); !std::isnan(p.x)) {
                    line.push_back(p);
                }
            }
            return line;
        };
        if (f.strip.kind == StripKind::turf || f.strip.kind == StripKind::turf_hole) {
            std::vector<Piece> pieces;
            bool whole = true;
            for (const auto& refs : f.refs) {
                pieces.push_back({refs, line_of(refs)});
                whole = whole && pieces.back().points.size() == refs.size();
            }
            int open = 0;
            for (Line& ring : whole ? join_rings(std::move(pieces), open) : std::vector<Line>{}) {
                f.strip.points = std::move(ring);
                strips.push_back(f.strip);
            }
            continue;
        }
        f.strip.points = line_of(f.refs.front());
        if (f.strip.points.size() > 1) {
            strips.push_back(f.strip);
        }
    }
    save_airfields(tiles, strips, kGrounds);
    return strips.size();
}

}  // namespace real
