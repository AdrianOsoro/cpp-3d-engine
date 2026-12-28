// Finds the runways, taxiways, aircraft stands and helipads of Victoria in the open map (OpenStreetMap, ODbL); the tiles know them
// only as paved ground.
#include "real/airfields.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

#include "real/osm_pbf.hpp"

namespace real {

namespace {

struct Found {
    std::int64_t id = 0;
    std::string kind, ref;
    double width = 0;
    bool grass = false;
    std::vector<std::int64_t> refs;
    std::vector<Metres> points;
};

bool in_victoria(Degrees d) { return d.lat > -39.3 && d.lat < -33.9 && d.lon > 140.9 && d.lon < 150.1; }

bool describe(std::span<const osm::Tag> tags, Found& out) {
    for (const osm::Tag& t : tags) {
        if (t.key == "aeroway" && (t.value == "runway" || t.value == "taxiway" || t.value == "parking_position" || t.value == "helipad")) {
            out.kind = t.value;
        } else if (t.key == "ref") {
            out.ref = t.value;
        } else if (t.key == "width") {
            std::from_chars(t.value.data(), t.value.data() + t.value.size(), out.width);
        } else if (t.key == "surface") {
            out.grass = t.value != "asphalt" && t.value != "concrete" && t.value != "paved";
        } else if ((t.key == "area" && t.value == "yes") || t.key == "abandoned" || t.key == "disused" || t.key == "proposed") {
            return false;
        }
    }
    std::erase_if(out.ref, [](char c) { return c == '|' || static_cast<unsigned char>(c) < ' '; });
    return !out.kind.empty();
}

}  // namespace

std::size_t write_airfields(const std::filesystem::path& map, const std::filesystem::path& tiles) {
    std::vector<Found> all;
    std::unordered_map<std::int64_t, Metres> places;
    osm::Wanted ways{.nodes = false, .ways = true, .relations = false, .places = false, .threads = 4, .keep = {}};
    osm::read_pbf(map, ways, [&](const osm::Block& b) {
        for (const osm::WayData& w : b.ways) {
            if (Found f; describe(b.tags_of(w.tags), f)) {
                f.id = w.id;
                f.refs.assign_range(b.refs_of(w));
                for (const std::int64_t n : f.refs) {
                    places.emplace(n, Metres{NAN, NAN});
                }
                all.push_back(std::move(f));
            }
        }
    });
    osm::Wanted nodes{.nodes = true, .ways = false, .relations = false, .places = false, .threads = 4, .keep = in_victoria};
    osm::read_pbf(map, nodes, [&](const osm::Block& b) {
        for (const osm::Node& n : b.nodes) {
            if (const auto at = places.find(n.id); at != places.end()) {
                at->second = Projection::to_blocks(n.at);
            }
            if (Found f; n.tags.count > 0 && describe(b.tags_of(n.tags), f)) {
                f.id = n.id;
                f.points = {Projection::to_blocks(n.at)};
                all.push_back(std::move(f));
            }
        }
    });
    std::ranges::sort(all, {}, &Found::id);
    std::vector<AirStrip> strips;
    for (Found& f : all) {
        for (const std::int64_t n : f.refs) {
            if (const Metres p = places.at(n); !std::isnan(p.x)) {
                f.points.push_back(p);
            }
        }
        const StripKind kind = f.kind == "runway" ? StripKind::runway : f.kind == "taxiway" ? StripKind::taxiway : f.kind == "helipad" ? StripKind::helipad : StripKind::stand;
        if (f.points.empty() || (f.points.size() < 2 && (kind == StripKind::runway || kind == StripKind::taxiway))) {
            continue;
        }
        strips.push_back({kind, f.ref, static_cast<int>(std::lround(f.width)), f.grass, f.points});
    }
    save_airfields(tiles, strips);
    return strips.size();
}

}  // namespace real
