// Settles what the map leaves open, by what stands near by. Everything here looks at whole things, never at one tile, so that
// all tiles say the same.
#include <algorithm>
#include <cmath>
#include <map>

#include "real/import.hpp"

namespace real {
namespace {

Box round(Metres p) { return {p.x, p.z, p.x, p.z}; }

// Simple 3D buildings: where parts cover an outline, the parts are built and the outline only lends them its name.
void settle_parts(MapData& map) {
    Finder parts;
    for (std::uint32_t i = 0; i < map.buildings.size(); ++i) {
        if (map.buildings[i].part) {
            parts.add(box_of(map.buildings[i].outline.outer), i);
        }
    }
    parts.finish();
    std::vector<bool> drop(map.buildings.size());
    for (std::uint32_t i = 0; i < map.buildings.size(); ++i) {
        const Building& whole = map.buildings[i];
        if (whole.part) {
            continue;
        }
        const auto near = parts.near(box_of(whole.outline.outer));
        if (near.empty()) {
            continue;
        }
        const auto places = samples(whole.outline, 80);
        const auto covered = std::ranges::count_if(places, [&](Metres p) { return std::ranges::any_of(near, [&](std::uint32_t k) { return inside(map.buildings[k].outline, p); }); });
        if (covered * 10 < static_cast<long>(places.size()) * 7) {
            continue;
        }
        drop[i] = true;
        ++map.count["building outlines replaced by their parts"];
        for (const std::uint32_t k : near) {
            Building& part = map.buildings[k];
            if (inside(whole.outline, samples(part.outline, 1).front())) {
                part.sort = part.sort == "yes" ? whole.sort : part.sort;
                part.name = part.name.empty() ? whole.name : part.name;
                part.house_number = part.house_number.empty() ? whole.house_number : part.house_number;
                part.street = part.street.empty() ? whole.street : part.street;
            }
        }
    }
    std::size_t i = 0;
    std::erase_if(map.buildings, [&](const Building&) { return drop[i++]; });
}

void hand_out_addresses(MapData& map) {
    Finder finder;
    for (std::uint32_t i = 0; i < map.addresses.size(); ++i) {
        finder.add(round(map.addresses[i].at), i);
    }
    finder.finish();
    for (Building& b : map.buildings) {
        if (!b.house_number.empty()) {
            continue;
        }
        const Box box = box_of(b.outline.outer);
        for (const std::uint32_t i : finder.near(box)) {
            const Address& a = map.addresses[i];
            if (box.holds(a.at) && inside(b.outline, a.at)) {
                b.house_number = a.number;
                b.street = b.street.empty() ? a.street : b.street;
                ++map.count["buildings numbered by an address on them"];
                break;
            }
        }
    }
}

// The map gives a station's name to a point between the tracks: "Flinders Street". Its building bears it with the word added.
void name_stations(MapData& map) {
    constexpr double kReach = 80;  // metres from the building's walls
    std::vector<const Spot*> stations;
    for (const Spot& s : map.spots) {
        if (s.kind == SpotKind::station && !s.name.empty()) {
            stations.push_back(&s);
        }
    }
    for (Building& b : map.buildings) {
        if (b.sort != "train_station" || !b.name.empty()) {
            continue;
        }
        double best = kReach;
        for (const Spot* s : stations) {
            const double apart = !box_of(b.outline.outer).wider(kReach).holds(s->at) ? kReach : inside(b.outline, s->at) ? 0 : distance_to_line(s->at, b.outline.outer);
            if (apart < best) {
                best = apart;
                b.name = s->name.ends_with("Station") ? s->name : s->name + " Station";
            }
        }
        map.count["station buildings named after their station"] += !b.name.empty();
    }
}

void settle_ways(MapData& map) {
    Finder trams, pavements, houses;
    for (std::uint32_t i = 0; i < map.ways.size(); ++i) {
        if (map.ways[i].kind == WayKind::tram && !map.ways[i].tunnel) {
            trams.add(box_of(map.ways[i].points), i);
        } else if (map.gaps[i].pavement) {
            pavements.add(box_of(map.ways[i].points), i);
        }
    }
    for (std::uint32_t i = 0; i < map.buildings.size(); ++i) {
        houses.add(round(map.buildings[i].outline.outer.front()), i);
    }
    trams.finish(), pavements.finish(), houses.finish();

    // The share of the way, walked in steps, where a line of the finder's runs within reach of a line beside it.
    const auto share = [&](const Way& way, const Finder& finder, double aside, double reach) {
        const double all = length_of(way.points);
        const int steps = std::clamp(static_cast<int>(all / 12), 1, 60);
        int hits = 0;
        for (int s = 0; s < steps; ++s) {
            const double at = all * (s + 0.5) / steps;
            const Metres p = along(way.points, at), q = along(way.points, std::min(all, at + 0.5)), o = along(way.points, std::max(0.0, at - 0.5));
            const double ahead = std::max(distance(o, q), 1e-6);
            // Right of someone walking east is south.
            const Metres beside{p.x - (q.z - o.z) / ahead * aside, p.z + (q.x - o.x) / ahead * aside};
            hits += std::ranges::any_of(finder.near(beside, reach), [&](std::uint32_t i) { return distance_to_line(beside, map.ways[i].points) < reach; });
        }
        return static_cast<double>(hits) / steps;
    };
    for (std::size_t i = 0; i < map.ways.size(); ++i) {
        Way& way = map.ways[i];
        const WayGaps& gaps = map.gaps[i];
        if (way.kind > WayKind::pedestrian) {
            continue;
        }
        const Metres middle = along(way.points, length_of(way.points) / 2);
        const bool built_up = houses.near(middle, 100).size() >= 5;
        way.tram_inside = !way.tunnel && way.kind != WayKind::motorway && way.kind != WayKind::service && way.kind != WayKind::laneway && share(way, trams, 0, way.width / 2.0 + 0.5) > 0.5;
        map.count["streets with trams"] += way.tram_inside;
        const bool street = way.kind == WayKind::residential || way.kind == WayKind::tertiary;
        if (gaps.parking && built_up && street && !way.one_way && !way.roundabout && !way.bridge && !way.tunnel && way.lanes + way.lanes_back == 2) {
            way.parking_left = way.parking_right = true;
            ++map.count["guessed: cars parked along a street"];
        }
        if (gaps.width && way.kind != WayKind::pedestrian) {
            ++map.count["guessed: width of a road"];
            const int parked = way.parking_left + way.parking_right;
            if (way.kind == WayKind::residential) {  // most suburban streets are 7.5 to 10 m from kerb to kerb
                way.width = static_cast<float>(way.lanes + way.lanes_back) * 2.7f + static_cast<float>(parked) * 1.4f;
            } else {
                way.width += static_cast<float>(parked) * 2.1f;
            }
            if (way.tram_inside) {
                way.width = std::max(way.width, way.one_way ? 6.5f : 13.0f);
            }
        }
        for (const bool right : {false, true}) {
            if (right ? !gaps.right : !gaps.left) {
                continue;
            }
            bool& path = right ? way.footpath_right : way.footpath_left;
            path = built_up && way.speed < 90 && way.kind != WayKind::pedestrian;
            const double aside = way.width / 2.0 + 3;
            if (path && share(way, pavements, right ? aside : -aside, 3.8) > 0.4) {
                path = false;  // it is there already, as a way of its own
                ++map.count["footpaths drawn as ways of their own"];
            } else {
                map.count["guessed: footpath beside a road"] += path;
            }
        }
        way.width = std::round(way.width * 10) / 10;
    }
}

// The same café as a point and as a building, a station as a point and as an area.
void merge_spots(MapData& map) {
    std::map<std::pair<SpotKind, std::string>, std::vector<std::uint32_t>> named;
    std::vector<bool> drop(map.spots.size());
    for (std::uint32_t i = 0; i < map.spots.size(); ++i) {
        const Spot& s = map.spots[i];
        // Stops of one name stand on both sides of the street and are two.
        if (!s.name.empty() && s.kind != SpotKind::tram_stop && s.kind != SpotKind::bus_stop && s.kind != SpotKind::station_entrance && s.kind != SpotKind::place_name && s.kind != SpotKind::toilets) {
            named[{s.kind, s.name}].push_back(i);
        }
    }
    for (const auto& [key, list] : named) {
        const double reach = key.first == SpotKind::station || key.first == SpotKind::school || key.first == SpotKind::hospital ? 350 : key.first == SpotKind::shop || key.first == SpotKind::food ? 40 : 25;
        for (std::size_t a = 0; a < list.size(); ++a) {
            for (std::size_t b = a + 1; b < list.size() && !drop[list[a]]; ++b) {
                if (!drop[list[b]] && distance(map.spots[list[a]].at, map.spots[list[b]].at) < reach) {
                    drop[list[b]] = true;
                    ++map.count["places given twice, taken once"];
                }
            }
        }
    }
    std::size_t i = 0;
    std::erase_if(map.spots, [&](const Spot&) { return drop[i++]; });
}

// Running water drawn as a line becomes a strip, but only where no outline of water covers it already.
void widen_streams(MapData& map) {
    Finder water;
    for (std::uint32_t i = 0; i < map.areas.size(); ++i) {
        if (map.areas[i].kind == AreaKind::river || map.areas[i].kind == AreaKind::lake) {
            water.add(box_of(map.areas[i].outline.outer), i);
        }
    }
    water.finish();
    std::vector<Area> strips;
    for (Way& stream : map.streams) {
        std::vector<Line> runs(1);
        for (const Metres p : stream.points) {
            if (std::ranges::any_of(water.near(p, 0), [&](std::uint32_t i) { return inside(map.areas[i].outline, p); })) {
                if (!runs.back().empty()) {
                    runs.back().push_back(p);  // as far as the bank
                    runs.emplace_back();
                }
            } else {
                runs.back().push_back(p);
            }
        }
        std::int64_t piece = 0;
        for (const Line& run : runs) {
            if (run.size() > 1) {
                Line edge = strip(run, stream.width);
                for (Metres& p : edge) {
                    p = {std::round(p.x * 100) / 100, std::round(p.z * 100) / 100};
                }
                Area& strip_area = strips.emplace_back();
                strip_area.id = stream.id + piece++ * kNextPiece;
                strip_area.kind = AreaKind::river, strip_area.name = stream.name;
                strip_area.outline.outer = std::move(edge);
            }
        }
    }
    map.count["streams drawn as lines"] = static_cast<long>(map.streams.size());
    std::ranges::move(strips, std::back_inserter(map.areas));
    map.streams.clear();
    map.streams.shrink_to_fit();
}

}  // namespace

void tidy(MapData& map) {
    settle_parts(map);
    hand_out_addresses(map);
    map.addresses.clear();
    map.addresses.shrink_to_fit();
    name_stations(map);
    settle_ways(map);
    merge_spots(map);
    widen_streams(map);
}

}  // namespace real
