// Writes the runways, taxiways and aircraft stands of Victoria from the open map as C++ source: list_airfields MAP.osm.pbf > FILE
// The tiles know them only as paved ground. Run it again when the map file is renewed; see src/real/airfields.cpp.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <exception>
#include <print>
#include <string>
#include <unordered_map>
#include <vector>

#include "real/osm_pbf.hpp"

namespace {

using namespace real;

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
    std::erase_if(out.ref, [](char c) { return c == '"' || c == '\\' || static_cast<unsigned char>(c) < ' '; });
    return !out.kind.empty();
}

}  // namespace

int main(int argc, char** argv) try {
    if (argc != 2) {
        std::println(stderr, "list_airfields MAP.osm.pbf");
        return 2;
    }
    std::vector<Found> all;
    std::unordered_map<std::int64_t, Metres> places;
    osm::Wanted ways{.nodes = false, .ways = true, .relations = false, .places = false, .threads = 4, .keep = {}};
    osm::read_pbf(argv[1], ways, [&](const osm::Block& b) {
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
    osm::read_pbf(argv[1], nodes, [&](const osm::Block& b) {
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
    std::println("// Made by src/app/list_airfields.cpp from OpenStreetMap (ODbL). Do not edit by hand.");
    std::println("#include \"real/airfields.hpp\"\n\nnamespace real {{\n\nconst std::vector<AirStrip>& airfield_strips() {{\n    static const std::vector<AirStrip> kStrips{{");
    for (Found& f : all) {
        for (const std::int64_t n : f.refs) {
            if (const Metres p = places.at(n); !std::isnan(p.x)) {
                f.points.push_back(p);
            }
        }
        if (f.points.empty() || (f.points.size() < 2 && f.kind != "parking_position" && f.kind != "helipad")) {
            continue;
        }
        std::print("        {{StripKind::{}, \"{}\", {}, {}, {{", f.kind == "parking_position" ? "stand" : f.kind, f.ref, std::lround(f.width), f.grass);
        for (std::size_t n = 0; n < f.points.size(); ++n) {
            std::print("{}{{{:.1f}, {:.1f}}}", n == 0 ? "" : ", ", f.points[n].x, f.points[n].z);
        }
        std::println("}}}},");
    }
    std::println("    }};\n    return kStrips;\n}}\n\n}}  // namespace real");
} catch (const std::exception& problem) {
    std::println(stderr, "{}", problem.what());
    return 1;
}
