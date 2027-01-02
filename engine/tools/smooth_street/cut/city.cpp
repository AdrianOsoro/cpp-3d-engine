// The City of Melbourne's files: buildings in slices, trees, and what stands on the footpaths.
#include <algorithm>
#include <stdexcept>
#include <string>

#include "engine/base/files.hpp"
#include "engine/tools/smooth_street/cut/cut.hpp"
#include "engine/tools/smooth_street/cut/json.hpp"

namespace street {

namespace {

bool is_inside(Point p) { return p.x > kCutWest && p.x < kCutEast && p.z > kCutNorth && p.z < kCutSouth; }

Point point_of(const Json& pair) {
    if (pair.list.size() < 2) {
        throw std::runtime_error("a place without two numbers");
    }
    return place_of(pair.list[0].number(), pair.list[1].number());
}
Line ring_of(const Json& list) {
    Line out;
    for (const Json& pair : list.list) {
        out.push_back(point_of(pair));
    }
    if (out.size() > 1 && out.front() == out.back()) {
        out.pop_back();
    }
    return out;
}

void read(const std::filesystem::path& file, const std::function<void(const Json& shape, const Json& words)>& use) {
    const engine::InputFile from(file);
    const engine::Bytes bytes = from.read(0, from.size());
    try {
        each_feature({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, [&](const Json& feature) {
            if (feature["geometry"].sort == Json::Sort::object) {
                use(feature["geometry"], feature["properties"]);
            }
        });
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(file.string() + ": " + error.what());
    }
}

void add_slice(const Json& rings, const Json& words, MapCut& to) {
    if (rings.list.empty()) {
        return;
    }
    Slice s{.structure = static_cast<std::int64_t>(words["structure_id"].number()),
            .low = words["footprint_min_elevation"].number(),
            .high = words["footprint_max_elevation"].number(),
            .foot = words["structure_min_elevation"].number(),
            .kind = words["footprint_type"].text,
            .roof = words["roof_type"].text,
            .outline = ring_of(rings.list.front()),
            .holes = {}};
    for (std::size_t i = 1; i < rings.list.size(); ++i) {
        s.holes.push_back(ring_of(rings.list[i]));
    }
    if (std::ranges::any_of(s.outline, is_inside) && s.high > s.low) {
        to.slices.push_back(std::move(s));
    }
}

}  // namespace

void cut_city(const std::filesystem::path& folder, MapCut& to) {
    read(folder / "2023-building-footprints.geojson", [&](const Json& shape, const Json& words) {
        const Json& rings = shape["coordinates"];
        if (shape["type"].text == "Polygon") {
            add_slice(rings, words, to);
        } else {
            for (const Json& one : rings.list) {
                add_slice(one, words, to);
            }
        }
    });
    // From below upwards, so that what comes later stands on what came before.
    std::ranges::stable_sort(to.slices, [](const Slice& a, const Slice& b) { return a.structure != b.structure ? a.structure < b.structure : a.low < b.low; });
    read(folder / "trees-with-species-and-dimensions-urban-forest.geojson", [&](const Json& shape, const Json& words) {
        if (const Point at = point_of(shape["coordinates"]); is_inside(at)) {
            constexpr double kCentimetre = 0.01;
            to.trees.push_back({.at = at, .kind = words["common_name"].text, .trunk = words["diameter_breast_height"].number() * kCentimetre});
        }
    });
    read(folder / "street-furniture-including-bollards-bicycle-rails-bins-drinking-fountains-horse-.geojson", [&](const Json& shape, const Json& words) {
        if (const Point at = point_of(shape["coordinates"]); is_inside(at)) {
            to.pieces.push_back({.at = at, .kind = words["type"].text, .what = words["description"].text});
        }
    });
}

MapCut cut_out(const std::filesystem::path& data) {
    MapCut out;
    cut_city(data / "city", out);
    cut_map(data / "osm" / "melbourne.osm.pbf", out);
    return out;
}

}  // namespace street
