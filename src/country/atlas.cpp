#include "country/atlas.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "core/noise.hpp"
#include "core/world.hpp"

namespace {

constexpr int kCityEvery = 2;            // regions between one city and the next
constexpr double kHalfCity = 256;
constexpr double kCityBlend = 150;       // how far beyond its edge a city's level ground fades into the land
constexpr double kLowestStreet = 68;
constexpr double kFreewayGrade = 0.06;
constexpr double kPavedGrade = 0.16;
constexpr double kBridgeAbove = 5;       // higher than this over the ground, a road needs a bridge
constexpr double kTunnelBelow = 14;
constexpr double kUnderpass = 7;         // from the road below up to the freeway's surface
constexpr double kOverWater = sea_level + 7;
constexpr double kOverRiver = 5;         // from a river's surface up to the road on a bridge
constexpr double kFootbridge = 2.5;
constexpr double kCapitalParking = 600;  // the freeway stops here; the old town has no cars
constexpr double kCapitalGateZ = 330;

double region_middle(int region) { return region * region_size + region_size / 2.0; }

}  // namespace

Atlas::Atlas(std::uint64_t seed)
    : seed_(stream_seed(seed, "atlas")), land_(seed),
      rivers_(seed, [this](double x, double z) { return dry_ground(x, z); }, [this](double x, double z) { return near_city(x, z); }) {
    // The capital's river comes in over its northern edge, from a lake among the peaks.
    Reach head{};
    constexpr double kFromX = 398, kFromZ = -80, kToX = 392, kToZ = 3;
    for (std::size_t i = 0; i < Reach::kPoints; ++i) {
        const double t = static_cast<double>(i) / (Reach::kPoints - 1);
        head.x[i] = lerp(kFromX, kToX, t);
        head.z[i] = lerp(kFromZ, kToZ, t);
    }
    const RiverHere mouth = land_.river(kToX, 0);
    head.half_from = head.half_to = mouth.half_width;
    head.level = head.next_level = mouth.level;
    constexpr double kTarn = 19;
    rivers_.add_fixed(head, kTarn);
}

double Atlas::ground(double x, double z) const { return rivers_.carve(x, z, dry_ground(x, z)); }

std::optional<int> Atlas::water(double x, double z) const {
    const double height = std::floor(ground(x, z));
    const auto here = rivers_.near(x, z);
    if (here && here->out < 0 && height < here->level) {
        return here->level;
    }
    return height < sea_level ? std::optional(sea_level) : std::nullopt;
}

// Rivers keep away from every city's level ground, and from the capital, which has its own.
bool Atlas::near_city(double x, double z) const {
    constexpr double kApart = 100;
    const int cx = kCityEvery * static_cast<int>(std::lround((x - kHalfCity) / (kCityEvery * region_size)));
    const int cz = kCityEvery * static_cast<int>(std::lround((z - kHalfCity) / (kCityEvery * region_size)));
    const auto site = city(cx, cz);
    return site && std::abs(x - site->x) < kHalfCity + kApart && std::abs(z - site->z) < kHalfCity + kApart;
}

std::optional<CitySite> Atlas::city(int region_x, int region_z) const {
    const auto [entry, is_new] = cities_.try_emplace({region_x, region_z});
    if (is_new) {
        entry->second = find_city(region_x, region_z);
    }
    return entry->second;
}

std::optional<CitySite> Atlas::find_city(int region_x, int region_z) const {
    if (region_x % kCityEvery != 0 || region_z % kCityEvery != 0) {
        return std::nullopt;
    }
    CitySite site{region_x, region_z, region_middle(region_x), region_middle(region_z), 0, Character::old_town};
    if (region_x == 0 && region_z == 0) {
        return site;
    }
    double sum = 0;
    for (int i = -2; i <= 2; ++i) {
        for (int k = -2; k <= 2; ++k) {
            sum += land_.height(site.x + i * 100, site.z + k * 100);
        }
    }
    const double average = sum / 25;
    if (average < 48) {
        return std::nullopt;  // open sea
    }
    site.ground = static_cast<int>(std::clamp(average, kLowestStreet, 110.0));
    constexpr int kModern = 4;
    site.character = static_cast<Character>(1 + hash_at(seed_, region_x, 1, region_z) % kModern);
    return site;
}

double Atlas::dry_ground(double x, double z) const {
    double height = land_.height(x, z);
    // Cities are far enough apart that at most one is near.
    const int cx = kCityEvery * static_cast<int>(std::lround((x - kHalfCity) / (kCityEvery * region_size)));
    const int cz = kCityEvery * static_cast<int>(std::lround((z - kHalfCity) / (kCityEvery * region_size)));
    const auto site = city(cx, cz);
    if (site && site->character != Character::old_town) {
        const double out = std::hypot(std::max(0.0, std::abs(x - site->x) - kHalfCity), std::max(0.0, std::abs(z - site->z) - kHalfCity));
        height = lerp(height, site->ground, smoothstep(kCityBlend, 8, out));
    }
    return height;
}

Climate Atlas::climate(double x, double z) const {
    // The capital's own weather is mild.
    const double away = smoothstep(500, 1100, std::hypot(x - kHalfCity, z - kHalfCity));
    const double warmth = 0.5 + (fbm2(seed_ ^ 0x71, x / 1300, z / 1300, 3) - 0.5) * away + 0.02 * (noise2(seed_ ^ 0x72, x / 9, z / 9) - 0.5);
    return warmth > 0.6 ? Climate::dry : warmth < 0.4 ? Climate::cold : Climate::mild;
}

std::optional<Village> Atlas::village(int region_x, int region_z) const {
    if (city(region_x, region_z)) {
        return std::nullopt;
    }
    Rng rng(hash_at(stream_seed(seed_, "villages"), region_x, 0, region_z));
    // A freeway crosses the middle of the region one way or the other, so villages keep to its sides.
    for (int attempt = 0; attempt < 24; ++attempt) {
        const double x = region_x * region_size + (rng.chance(0.5) ? rng.range(90, 160) : rng.range(352, 422));
        const double z = region_z * region_size + (rng.chance(0.5) ? rng.range(90, 160) : rng.range(352, 422));
        const auto water = rivers_.near(x, z);
        constexpr double kGreen = 42;  // between the middle of a village and a river
        if (water && water->out < kGreen) {
            continue;
        }
        double low = 1e9, high = -1e9;
        for (const int i : {-30, 0, 30}) {
            for (const int k : {-30, 0, 30}) {
                const double h = ground(x + i, z + k);
                low = std::min(low, h);
                high = std::max(high, h);
            }
        }
        if (low > sea_level + 2 && high - low < 16 + attempt) {
            return Village{x, z, (low + high) / 2};
        }
    }
    return std::nullopt;
}

Atlas::RoadPtr Atlas::lay(RoadKind kind, Node from, Node to, std::uint64_t noise, double bend, double grade, const std::vector<RoadPtr>& pass_under) const {
    auto road = std::make_shared<Highway>();
    road->kind = kind;
    const double length = std::hypot(to.x - from.x, to.z - from.z);
    const double ax = (to.x - from.x) / length, az = (to.z - from.z) / length;
    const auto place = [&](double t) {
        // Leaves both ends in a straight line, and wanders between them.
        const double window = std::pow(std::sin(t * std::numbers::pi), 2);
        const double side = 2 * bend * (fbm2(noise, t * length / 190, 0.5, 2) - 0.5) * window;
        return std::pair{from.x + ax * length * t - az * side, from.z + az * length * t + ax * side};
    };
    const int count = std::max(2, static_cast<int>(length * 1.15));
    std::vector<double> land;
    std::vector<double> least_by_water;  // the lowest the road may lie because of a river there
    double travelled = 0;
    for (int i = 0; i <= count; ++i) {
        const auto [x, z] = place(static_cast<double>(i) / count);
        const auto [nx, nz] = place((i + 0.5) / count);
        const auto [px, pz] = place((i - 0.5) / count);
        const double step = std::hypot(nx - px, nz - pz);
        if (i > 0) {
            travelled += std::hypot(x - road->points.back().x, z - road->points.back().z);
        }
        road->points.push_back({x, z, 0, (nx - px) / step, (nz - pz) / step, travelled, Carried::ground});
        land.push_back(ground(x, z));
        const auto river = rivers_.near(x, z);
        const double beside = river ? river->out - half_width_of(kind) : 1e9;
        const double clear = kind == RoadKind::freeway || kind == RoadKind::paved ? kOverRiver : kFootbridge;
        least_by_water.push_back(beside < 1 ? river->level + clear : beside < 6 ? river->level + 1.5 : 0);
    }

    // Follow the land smoothly, clear of the sea, then limit the slope.
    const int n = count + 1;
    const int smoothing = kind == RoadKind::freeway ? 40 : kind == RoadKind::paved ? 12 : 4;
    std::vector<double> sums(static_cast<std::size_t>(n) + 1, 0.0);
    for (int i = 0; i < n; ++i) {
        sums[static_cast<std::size_t>(i) + 1] = sums[static_cast<std::size_t>(i)] + land[static_cast<std::size_t>(i)];
    }
    std::vector<double> h(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const int a = std::max(0, i - smoothing), b = std::min(n, i + smoothing + 1);
        const double mean = (sums[static_cast<std::size_t>(b)] - sums[static_cast<std::size_t>(a)]) / (b - a);
        h[static_cast<std::size_t>(i)] = std::max(mean, land[static_cast<std::size_t>(i)] < sea_level + 1 ? kOverWater : sea_level + 2.0);
    }
    for (int i = 0; i < n; ++i) {
        const RoadPoint& p = road->points[static_cast<std::size_t>(i)];
        for (const RoadPtr& above : pass_under) {
            if (p.x < above->x0 || p.x > above->x1 || p.z < above->z0 || p.z > above->z1) {
                continue;
            }
            for (const RoadPoint& q : above->points) {
                if (std::hypot(p.x - q.x, p.z - q.z) < half_width_of(RoadKind::freeway) + half_width_of(kind) + 2) {
                    h[static_cast<std::size_t>(i)] = std::min(h[static_cast<std::size_t>(i)], std::floor(q.height) - kUnderpass);
                }
            }
        }
    }
    // Up to the bridges in good time, for the steps below only ever lower a road.
    const auto rise = [&](int i, int step) {
        const auto at = static_cast<std::size_t>(i);
        least_by_water[at] = std::max(least_by_water[at], least_by_water[static_cast<std::size_t>(i + step)] - grade * 0.95);
    };
    for (int i = 1; i < n; ++i) {
        rise(i, -1);
    }
    for (int i = n - 2; i >= 0; --i) {
        rise(i, 1);
    }
    for (int i = 0; i < n; ++i) {
        h[static_cast<std::size_t>(i)] = std::max(h[static_cast<std::size_t>(i)], least_by_water[static_cast<std::size_t>(i)]);
    }
    h.front() = from.height;
    h.back() = to.height;
    const auto pass = [&](auto better) {
        for (int i = 1; i < n; ++i) {
            better(h[static_cast<std::size_t>(i)], h[static_cast<std::size_t>(i) - 1]);
        }
        for (int i = n - 2; i >= 0; --i) {
            better(h[static_cast<std::size_t>(i)], h[static_cast<std::size_t>(i) + 1]);
        }
    };
    pass([&](double& mine, double next) { mine = std::min(mine, next + grade); });
    // The ends are fixed, so the road may not sink faster than it can climb back to them.
    for (int i = 0; i < n; ++i) {
        const double least = std::max(from.height - grade * i, to.height - grade * (n - 1 - i));
        h[static_cast<std::size_t>(i)] = std::max(h[static_cast<std::size_t>(i)], least);
    }
    road->x0 = road->z0 = 1e9;
    road->x1 = road->z1 = -1e9;
    for (int i = 0; i < n; ++i) {
        RoadPoint& p = road->points[static_cast<std::size_t>(i)];
        p.height = h[static_cast<std::size_t>(i)];
        const double over = p.height - land[static_cast<std::size_t>(i)];
        const auto river = rivers_.near(p.x, p.z);
        const bool wet = land[static_cast<std::size_t>(i)] < sea_level + 1 || (river && river->out < half_width_of(kind) + 0.5);
        p.carried = over > kBridgeAbove || wet ? Carried::bridge : over < -kTunnelBelow ? Carried::tunnel : Carried::ground;
        constexpr double kMargin = 60;  // embankments reach this far
        road->x0 = std::min(road->x0, p.x - kMargin);
        road->z0 = std::min(road->z0, p.z - kMargin);
        road->x1 = std::max(road->x1, p.x + kMargin);
        road->z1 = std::max(road->z1, p.z + kMargin);
    }
    return road;
}

Atlas::RoadPtr Atlas::freeway(int region_x, int region_z, bool east) const {
    const auto [entry, is_new] = made_.try_emplace({{region_x, region_z}, east ? 0 : 1});
    if (!is_new) {
        return entry->second;
    }
    const auto from = city(region_x, region_z);
    const auto to = city(region_x + (east ? kCityEvery : 0), region_z + (east ? 0 : kCityEvery));
    if (!from || !to) {
        return nullptr;
    }
    const auto old = [](const CitySite& site) { return site.character == Character::old_town; };
    if (!east && (old(*from) || old(*to))) {
        return nullptr;  // the capital has a mountain behind it and the sea in front
    }
    Node a{from->x + (east ? kHalfCity : 0), from->z + (east ? 0 : kHalfCity), static_cast<double>(from->ground)};
    Node b{to->x - (east ? kHalfCity : 0), to->z - (east ? 0 : kHalfCity), static_cast<double>(to->ground)};
    if (old(*from)) {
        a = {kCapitalParking, kCapitalGateZ, 0};
        a.height = std::max(ground(a.x, a.z), sea_level + 3.0);
    }
    if (old(*to)) {
        b = {region_size - kCapitalParking, kCapitalGateZ, 0};
        b.height = std::max(ground(b.x, b.z), sea_level + 3.0);
    }
    entry->second = lay(RoadKind::freeway, a, b, hash_at(seed_, region_x, east ? 2 : 3, region_z), 95, kFreewayGrade, {});
    return entry->second;
}

std::vector<Atlas::RoadPtr> Atlas::freeways_near(int region_x, int region_z) const {
    std::vector<RoadPtr> found;
    for (int x = region_x - kCityEvery; x <= region_x + 1; ++x) {
        for (int z = region_z - kCityEvery; z <= region_z + 1; ++z) {
            for (const bool east : {true, false}) {
                if (auto road = freeway(x, z, east)) {
                    found.push_back(std::move(road));
                }
            }
        }
    }
    return found;
}

std::optional<Atlas::Node> Atlas::country_node(int region_x, int region_z, Node towards) const {
    if (const auto site = city(region_x, region_z)) {
        if (site->character == Character::old_town) {
            return std::nullopt;
        }
        // Country roads enter a city along its second street, on the side they come from.
        constexpr double kSecondStreet = 128;
        const double dx = towards.x - site->x, dz = towards.z - site->z;
        const double side = (std::abs(dx) > std::abs(dz) ? dz : dx) > 0 ? kSecondStreet : -kSecondStreet;
        if (std::abs(dx) > std::abs(dz)) {
            return Node{site->x + (dx > 0 ? kHalfCity : -kHalfCity), site->z + side, static_cast<double>(site->ground)};
        }
        return Node{site->x + side, site->z + (dz > 0 ? kHalfCity : -kHalfCity), static_cast<double>(site->ground)};
    }
    const auto place = village(region_x, region_z);
    return place ? std::optional(Node{place->x, place->z, place->ground}) : std::nullopt;
}

Atlas::RoadPtr Atlas::country_road(int region_x, int region_z, bool east) const {
    const auto [entry, is_new] = made_.try_emplace({{region_x, region_z}, east ? 2 : 3});
    if (!is_new) {
        return entry->second;
    }
    const int other_x = region_x + (east ? 1 : 0), other_z = region_z + (east ? 0 : 1);
    const auto middle = [&](int x, int z) {
        const auto place = village(x, z);
        return place ? Node{place->x, place->z, 0} : Node{region_middle(x), region_middle(z), 0};
    };
    const auto a = country_node(region_x, region_z, middle(other_x, other_z));
    const auto b = country_node(other_x, other_z, middle(region_x, region_z));
    if (a && b) {
        const double length = std::hypot(a->x - b->x, a->z - b->z);
        entry->second = lay(RoadKind::paved, *a, *b, hash_at(seed_, region_x, east ? 4 : 5, region_z), std::min(45.0, length / 6), kPavedGrade,
                            freeways_near(region_x, region_z));
    }
    return entry->second;
}

// Dirt tracks to the farms and a footpath into the hills, all within the village's own region.
std::vector<Atlas::RoadPtr> Atlas::tracks(int region_x, int region_z) const {
    std::vector<RoadPtr> found;
    const auto place = village(region_x, region_z);
    if (!place) {
        return found;
    }
    constexpr int kTracks = 4;
    for (int i = 0; i < kTracks; ++i) {
        const auto [entry, is_new] = made_.try_emplace({{region_x, region_z}, 4 + i});
        if (is_new) {
            Rng rng(hash_at(stream_seed(seed_, "tracks"), region_x, i, region_z));
            const double angle = (i + rng.range(0.1, 0.9)) * 2 * std::numbers::pi / kTracks;
            const double length = rng.range(90, 170);
            constexpr double kMargin = 24;
            const double x = std::clamp(place->x + std::cos(angle) * length, region_x * region_size + kMargin, (region_x + 1) * region_size - kMargin);
            const double z = std::clamp(place->z + std::sin(angle) * length, region_z * region_size + kMargin, (region_z + 1) * region_size - kMargin);
            const double end = ground(x, z);
            if (end > sea_level + 1 && !water(x, z) && std::hypot(x - place->x, z - place->z) > 50) {
                entry->second = lay(i == 0 ? RoadKind::path : RoadKind::dirt, {place->x, place->z, place->ground}, {x, z, end}, rng.bits(), 22, 0.4,
                                    freeways_near(region_x, region_z));
            }
        }
        if (entry->second) {
            found.push_back(entry->second);
        }
    }
    return found;
}

std::vector<Atlas::RoadPtr> Atlas::roads(int region_x, int region_z) const {
    std::vector<RoadPtr> all = freeways_near(region_x, region_z);
    for (int x = region_x - 1; x <= region_x + 1; ++x) {
        for (int z = region_z - 1; z <= region_z + 1; ++z) {
            for (const bool east : {true, false}) {
                if (auto road = country_road(x, z, east)) {
                    all.push_back(std::move(road));
                }
            }
        }
    }
    for (RoadPtr& road : tracks(region_x, region_z)) {
        all.push_back(std::move(road));
    }
    // The paved road from the freeway's end to the capital's east and west gates.
    if (region_z == 0 && (region_x == 1 || region_x == -1)) {
        const bool east = region_x == 1;
        const double edge = east ? region_size + 1.0 : -2.0;
        const double z = east ? kCapitalGateZ : 338;
        const double parking = east ? kCapitalParking : region_size - kCapitalParking;
        all.push_back(lay(RoadKind::paved, {edge, z, std::max(ground(edge, z), sea_level + 2.0)},
                          {parking, kCapitalGateZ, std::max(ground(parking, kCapitalGateZ), sea_level + 3.0)}, seed_ ^ 0x55, 4, kPavedGrade, {}));
    }
    const double x0 = region_x * region_size, z0 = region_z * region_size;
    std::erase_if(all, [&](const RoadPtr& road) {
        return road->x1 < x0 || road->x0 > x0 + region_size || road->z1 < z0 || road->z0 > z0 + region_size;
    });
    std::ranges::stable_sort(all, {}, [](const RoadPtr& road) { return road->kind; });
    return all;
}
