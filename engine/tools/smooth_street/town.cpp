#include "engine/tools/smooth_street/town.hpp"

#include <algorithm>
#include <format>

#include "engine/tools/smooth_street/road_things.hpp"
#include "engine/tools/smooth_street/station.hpp"

namespace street {

namespace {

// In the evening the station is lit from below, in the colour of old lamps; photographs show it so. Where the lights stand is by eye.
void light_station(Town& to) {
    struct Light {
        double u, v, high;
        float strength;
    };
    for (const Light& one : {Light{-23, 3, 6.5, 70}, {-26, 6, 15, 60}, {-33, -1.5, 9, 45}, {-17.5, 15, 9, 45}, {-16, 27, 9, 45}, {-46, -3, 9, 45}, {-25, 5.5, 23, 45}, {-35.5, 4, 29.5, 40}, {-24, 15, 29.5, 40}}) {
        to.lamps.push_back({.at = engine::Place{} + spot(one.u, one.v, one.high + 2), .light = Vec3{1.0F, 0.62F, 0.24F} * (one.strength * 0.13F), .reach = 20});
    }
    for (double u = -60; u > -280; u -= 12) {
        to.lamps.push_back({.at = engine::Place{} + spot(u, -2.5, 15), .light = Vec3{1.0F, 0.66F, 0.30F} * 6, .reach = 16});
    }
    for (const double v : {3.0, 9.0, 15.0}) {  // the hall behind the arch
        to.lamps.push_back({.at = engine::Place{} + spot(-29.5 - v * 0.7, 9.5 + v * 0.7, 13.6), .light = Vec3{1.0F, 0.85F, 0.58F} * 3, .reach = 11});
    }
}

// The Yarra at its usual height: flat squares, each where there is water in the map, for a card that has any water before it has to look for its bed. The banks hide the rest of a square.
void lay_river(Town& to, const MapCut& cut) {
    constexpr double kWide = 100, kFine = 10;
    const auto has_water = [&](double u, double v) {
        for (double x = 0; x <= kWide; x += kFine) {
            for (double z = 0; z <= kWide; z += kFine) {
                const Point at = in_grid(u + x, v + z);
                if (std::ranges::any_of(cut.things, [&](const Thing& one) { return one.closed && one.word("natural") == "water" && is_in(one.line, at); })) {
                    return true;
                }
            }
        }
        return false;
    };
    for (double v = 0; v < kOuterSouth; v += kWide) {
        for (double u = kOuterWest; u < kOuterEast; u += kWide) {
            if (has_water(u, v)) {
                const Vec3 corner = spot(u, v, kRiverHigh);
                to.river.push_back({.corner = engine::Place{} + corner, .along = spot(u, v + kWide, kRiverHigh) - corner, .across = spot(u + kWide, v, kRiverHigh) - corner});
            }
        }
    }
}

}  // namespace

Town build_town(const MapCut& cut, const Scans* scans) {
    Town out;
    const Land land(cut);
    for (Ground& piece : land.meshes()) {
        out.built.push_back({.name = std::format("ground {}", piece.tile), .solid = std::move(piece.solid), .casts = false, .tile = piece.tile});
    }
    if (scans != nullptr) {
        out.ground = paint_ground(land, *scans);
    }
    const auto painted = [&](Point at) { return !out.ground.empty() && tile_at(at) >= 0 && is_painted(tile_at(at)); };
    out.built.push_back({.name = "road marks", .solid = road_marks(land, painted), .casts = false});
    build_road_things(out, land);
    build_plain_houses(out, cut, land), build_outskirts(out, cut, land);
    Built station{.name = "station", .solid = {}};
    build_entrance(station.solid), build_domes(station.solid), build_long_front(station.solid, land), build_sheds(station.solid, land);
    out.built.push_back(std::move(station));
    build_cathedral(out), build_corner_house(out), build_square(out, cut, land), build_bridge(out);
    build_tramway(out, land), build_trams(out, land), build_bollards(out, cut, land);
    build_furniture(out, cut, land), build_bicycles(out), build_trees(out, cut, land), build_parking(out, land);
    light_station(out);
    constexpr int kPeople = 150;
    out.people = find_passers(out, cut, land, kPeople);
    build_pigeons(out, land);
    lay_river(out, cut);
    return out;
}

}  // namespace street
