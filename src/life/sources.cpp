#include "life/sources.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

#include "country/halt.hpp"
#include "country/resort.hpp"
#include "country/terminus.hpp"
#include "country/trackside.hpp"
#include "life/course.hpp"
#include "metro/subway.hpp"

namespace transit {

namespace {

constexpr double kSurface = sea_level + 0.9;
constexpr double kTrees = 15, kOldTown = 60, kCityTowers = 240;  // how high things may stand on the land
constexpr double kHighFlight = 172;

// The top of whatever may stand at a place.
Obstruction highest_on(const Atlas& atlas) {
    return [&atlas](double x, double z) {
        const int rx = static_cast<int>(std::floor(x / region_size)), rz = static_cast<int>(std::floor(z / region_size));
        const double ground = std::max(atlas.ground(x, z), static_cast<double>(sea_level));
        if (rx == 0 && rz == 0) {
            return ground + kOldTown;
        }
        return ground + (atlas.city(rx, rz) ? kCityTowers : kTrees);
    };
}

std::pair<long, long> place_of(const Spot& at) { return {std::lround(at.x), std::lround(at.z)}; }

// A boat trip from the head of a resort's pier, out to sea and back.
std::optional<Found> cruise(const Atlas& atlas, const Fleet& fleet, const Resort& r, std::uint64_t seed) {
    const auto head = std::ranges::find_if(r.zones, [&](const Zone& z) { return z.kind == ZoneKind::funfair; });
    // Without a funfair the pier ends in a wide platform, the last zone of its kind.
    const auto last = std::ranges::find_last_if(r.zones, [](const Zone& z) { return z.kind == ZoneKind::pier; });
    if (r.pier_at <= 0 || (head == r.zones.end() && last.empty())) {
        return std::nullopt;
    }
    const Zone& end = head != r.zones.end() ? *head : *last.begin();
    const double ox = dx(r.sea), oz = dz(r.sea);            // out to sea
    const double ax = dx(turn(r.sea, 1)), az = dz(turn(r.sea, 1));  // along the coast
    const double mx = (end.x0 + end.x1 + 1) / 2.0, mz = (end.z0 + end.z1 + 1) / 2.0;
    const double reach = (std::abs(ox) * (end.x1 - end.x0 + 1) + std::abs(oz) * (end.z1 - end.z0 + 1)) / 2.0;
    const double half = std::min(9.0, (std::abs(ax) * (end.x1 - end.x0 + 1) + std::abs(az) * (end.z1 - end.z0 + 1)) / 2.0 - 1);
    constexpr double kHalfFerry = 3.6;
    const auto off = [&](double out, double along, double y) { return Spot{mx + ox * out + ax * along, y, mz + oz * out + az * along}; };
    Pier pier{std::format("Pier {} {}", r.region_x, r.region_z), off(reach + kHalfFerry + 0.6, 0, kSurface), ax, az, {}};
    pier.place = {"Pier", off(reach - 1.6, -half, end.y + 1), off(reach - 1.6, half, end.y + 1), -ox, -oz, 1.6, 8, {off(-reach - 20, 0, end.y + 1)}, 1e9};
    // As far out as there is deep water.
    for (const double far : {190.0, 140.0, 100.0}) {
        const std::vector<Spot> way{off(reach + far * 0.4, 75, kSurface), off(reach + far, 60, kSurface), off(reach + far, -60, kSurface), off(reach + far * 0.4, -75, kSurface)};
        auto line = make_ferry(fleet, pier.name, pier, pier, way, false, seed);
        const bool deep = line && std::ranges::all_of(line->duties[0].trips, [&](const Trip& trip) {
            return std::ranges::all_of(trip.course.guide().points, [&](const Spot& p) { return std::hypot(p.x - pier.berth.x, p.z - pier.berth.z) < 30 || atlas.ground(p.x, p.z) < sea_level - 3; });
        });
        if (deep) {
            const auto place = place_of(pier.berth);
            return Found{std::move(*line), {}, place};
        }
    }
    return std::nullopt;
}

// A level meadow near a village where balloons and helicopters come down.
std::optional<Pad> meadow(const Atlas& atlas, int region_x, int region_z, const Village& village, std::uint64_t seed) {
    const auto roads = atlas.roads(region_x, region_z);
    const auto built = atlas.built_up(region_x, region_z);
    Rng rng(hash_at(seed, region_x, 5, region_z));
    constexpr double kRadius = 7;
    for (int attempt = 0; attempt < 60; ++attempt) {
        const double angle = rng.range(0, 2 * std::numbers::pi), away = rng.range(75, 150);
        const double x = std::floor(village.x + std::cos(angle) * away) + 0.5, z = std::floor(village.z + std::sin(angle) * away) + 0.5;
        const double lx = x - region_x * region_size, lz = z - region_z * region_size, ground = std::floor(atlas.ground(x, z));
        if (std::min(lx, lz) < 30 || std::max(lx, lz) > region_size - 30 || ground <= sea_level + 1) {
            continue;
        }
        bool good = std::ranges::none_of(built, [&](const Footprint& f) { return x > f.x0 - 12 && x < f.x1 + 12 && z > f.z0 - 12 && z < f.z1 + 12; });
        for (int i = 0; i < 16 && good; ++i) {
            const double a = i * std::numbers::pi / 8, d = i % 2 == 0 ? kRadius : kRadius / 2;
            good = std::floor(atlas.ground(x + std::cos(a) * d, z + std::sin(a) * d)) == ground;
        }
        for (const auto& road : roads) {
            good = good && std::ranges::none_of(road->points, [&](const RoadPoint& p) { return std::hypot(p.x - x, p.z - z) < half_width_of(road->kind) + 12; });
        }
        if (good) {
            const double y = ground + 1;
            return Pad{std::format("Meadow {} {}", region_x, region_z), {x, y, z}, {"Meadow", {x - 2, y, z + 2.6}, {x + 2, y, z + 2.6}, 0, 1, 2.2, 3, {{x, y, z + 7}}, 1e9}};
        }
    }
    return std::nullopt;
}

// An airliner high above, straight across several regions.
Found overflight(const Fleet& fleet, int region_x, int region_z, std::uint64_t seed) {
    Rng rng(hash_at(stream_seed(seed, "high"), region_x, 0, region_z));
    const double angle = rng.range(0, 2 * std::numbers::pi), ax = std::cos(angle), az = std::sin(angle);
    const double x = (region_x + rng.range(0.3, 0.7)) * region_size, z = (region_z + rng.range(0.3, 0.7)) * region_size, y = kHighFlight + rng.range(-6, 10);
    constexpr double kHalf = 420, kSpeed = 24;
    Guide guide;
    for (double s = -kHalf; s <= kHalf; s += 12) {
        guide.add({x + ax * s, y, z + az * s});
    }
    const double length = guide.length();
    GuidedLine line{std::format("High flight {} {}", region_x, region_z), LineKind::aircraft, {6, 6, 4}, {}, {}, {}, {}, true, 1e9, 0};
    line.consists.push_back(distant_airliner(fleet));
    std::vector<Trip> trips;
    trips.push_back({Course(std::move(guide), {kSpeed}, {{0, rng.range(150, 330), -1}, {length, 1, -1}}, line.motion), false});
    line.duties.emplace_back(std::move(trips));
    line.runs.push_back({0, rng.range(0, line.duties[0].cycle), 0, false});
    return {std::move(line), {}, {std::lround(x), std::lround(z)}};
}

std::string place_name(const Atlas& atlas, double x, double z) {
    static constexpr std::array<std::string_view, 5> kAt{"Old Town", "Central", "Mill Road", "Sands", "Park"};
    const auto city = atlas.city(static_cast<int>(std::floor(x / region_size)), static_cast<int>(std::floor(z / region_size)));
    return std::format("{} station", kAt[static_cast<std::size_t>(city ? city->character : Character::old_town)]);
}

Terminus end_of(const Atlas& atlas, const ::Terminus& t) {
    // Trains use the free track on the side where they come in. Seen along the line, the far end is the other way round.
    const int way = t.at_end ? -1 : 1, arrives = t.at_end ? kKerbSide : -kKerbSide;
    double track = 0;
    for (const StationTrack& s : t.tracks()) {
        if (!s.stands && (track == 0 || s.beside * way * arrives > 0)) {
            track = s.beside * way;
        }
    }
    // The platforms lie between the outer and the main tracks.
    const int platform = (track > 0 ? 1 : -1) * (std::abs(track) > kMainTrack ? -1 : 1);
    return {place_name(atlas, t.x, t.z), 3, kPlatformEnd - kBuffers - 1.0, kPlatformEnd + 6.0 - kBuffers, kThroatEnd - 4.0 - kBuffers, kTrainFloor, kPlatformEdge, 0.5, track, platform};
}

// Two trains on the railway between two cities, and what they cross. Found in every region that the line runs through.
std::optional<Found> railway(const Atlas& atlas, const Fleet& fleet, const std::shared_ptr<const Highway>& rails, std::uint64_t seed) {
    const auto region = [](const RoadPoint& p) { return std::pair{static_cast<int>(std::floor(p.x / region_size)), static_cast<int>(std::floor(p.z / region_size))}; };
    std::optional<Terminus> first, last;
    for (const RoadPoint* p : {&rails->points.front(), &rails->points.back()}) {
        const auto [x, z] = region(*p);
        for (const ::Terminus& t : termini_near(atlas, x, z)) {
            if (t.rails->points.front().x == rails->points.front().x && t.rails->points.front().z == rails->points.front().z) {
                (t.at_end ? last : first) = end_of(atlas, t);
            }
        }
    }
    if (!first || !last) {
        return std::nullopt;
    }
    RailPlan plan{std::format("Railway {:.0f} {:.0f}", rails->points.front().x, rails->points.front().z), {}, kMainTrack, *first, *last, 20};
    std::vector<std::pair<int, int>> regions;
    for (const RoadPoint& p : rails->points) {
        plan.middle.push_back({p.x, p.height + 1, p.z});
        if (std::ranges::find(regions, region(p)) == regions.end()) {
            regions.push_back(region(p));
        }
    }
    std::vector<RoadCrossing> crossings;
    std::vector<const Highway*> known;
    for (const auto& [x, z] : regions) {
        if (const auto halt = halt_in(atlas, x, z); halt && halt->rails->points.front().x == rails->points.front().x && halt->rails->points.front().z == rails->points.front().z) {
            plan.on_the_way.push_back({"Village halt", halt->begin, halt->end, kTrainFloor, kHaltEdge - kMainTrack});
        }
        for (const auto& road : atlas.roads(x, z)) {
            if (road->kind != RoadKind::paved || std::ranges::find(known, road.get()) != known.end()) {
                continue;
            }
            known.push_back(road.get());
            for (const LevelCrossing& c : level_crossings(*rails, *road)) {
                const Spot at{c.x, c.height + 1.5, c.z};
                if (std::ranges::any_of(crossings, [&](const RoadCrossing& other) { return std::hypot(other.at.x - at.x, other.at.z - at.z) < 8; })) {
                    continue;
                }
                const RoadPoint& r = road->points[c.road_point];
                // The bar of those who drive along the road's own direction comes first.
                std::array<RoadCrossing::Bar, 2> bars;
                for (const LevelCrossing::Bar& b : c.bars) {
                    const bool before = (b.x + 0.5 - c.x) * r.along_x + (b.z + 0.5 - c.z) * r.along_z < 0;
                    bars[before ? 0 : 1] = {{b.x + 0.5, b.y + 0.5, b.z + 0.5}, b.across_x, b.across_z};
                }
                crossings.push_back({at, r.along_x, r.along_z, 3.9, kMainTrack + 5, bars});
            }
        }
    }
    std::ranges::sort(plan.on_the_way, {}, &WayStop::from);
    return Found{make_railway(fleet, plan, seed), std::move(crossings), place_of(plan.middle.front())};
}

void underground(const Fleet& fleet, const CitySite& site, std::uint64_t seed, std::vector<Found>& found) {
    for (const metro::SubwayLine& s : metro::subway_lines(site)) {
        ThroughPlan plan{std::format("Underground {} {} {}", site.region_x, site.region_z, static_cast<int>(s.heading)), LineKind::metro, {}, metro::kSubwayTrack, {}, {"Gate", "Market", "Museum", "Garden"}, metro::kSubwayPlatform - 2.0, kTrainFloor, kPlatformEdge};
        const double ax = dx(s.heading), az = dz(s.heading);
        for (int u = s.from; u <= s.to; ++u) {
            plan.middle.push_back({s.x + ax * u, s.track + 1.0, s.z + az * u});
        }
        for (const int stop : s.stops) {
            plan.stops.push_back(stop - s.from);
        }
        plan.ceiling = site.ground - 1.0;
        found.push_back({make_through_line(fleet, plan, seed), {}, {std::lround(s.x), std::lround(s.z)}});
    }
}

}  // namespace

std::vector<Found> lines_in(const Atlas& atlas, const Fleet& fleet, int region_x, int region_z, std::uint64_t seed) {
    std::vector<Found> found;
    const Obstruction highest = highest_on(atlas);
    const std::uint64_t own = hash_at(seed, region_x, 1, region_z);
    if ((region_x + region_z) % 2 == 0 && !(region_x == 0 && region_z == 0) && !atlas.city(region_x, region_z)) {
        found.push_back(overflight(fleet, region_x, region_z, seed));
    }
    for (const Resort& r : find_coast(atlas, region_x, region_z).resorts) {
        if (auto trip = cruise(atlas, fleet, r, own)) {
            found.push_back(std::move(*trip));
        }
    }
    for (const auto& road : atlas.roads(region_x, region_z)) {
        if (road->kind == RoadKind::rail) {
            if (auto line = railway(atlas, fleet, road, seed)) {
                found.push_back(std::move(*line));
            }
        }
    }
    if (const auto site = atlas.city(region_x, region_z); site && !(region_x == 0 && region_z == 0)) {
        underground(fleet, *site, own, found);
    }
    if (const auto village = atlas.village(region_x, region_z)) {
        if (const auto pad = meadow(atlas, region_x, region_z, *village, own)) {
            std::optional<GuidedLine> line;
            if (own % 3 == 0) {
                // Round past the village and over the fields.
                const Spot& p = pad->at;
                const double wx = village->x - p.x, wz = village->z - p.z;
                line = make_helicopter_tour(fleet, *pad, {{p.x + wx * 1.4, p.y, p.z + wz * 1.4}, {p.x + wx - wz, p.y, p.z + wz + wx}, {p.x - wz, p.y, p.z + wx}}, highest, own);
            } else {
                line = make_balloon_flight(fleet, *pad, highest, own);
            }
            if (line) {
                found.push_back({std::move(*line), {}, place_of(pad->at)});
            }
        }
    }
    return found;
}

}  // namespace transit
