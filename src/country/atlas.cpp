#include "country/atlas.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "city/plan.hpp"
#include "core/noise.hpp"
#include "core/world.hpp"
#include "country/relief.hpp"

namespace {

constexpr int kCityEvery = 2;            // regions between one city and the next
constexpr double kHalfCity = 256;
constexpr double kCityBlend = 240;       // how far beyond its edge a city's level ground fades into the land
constexpr double kLowestStreet = 68;
constexpr double kFreewayGrade = 0.045;
constexpr double kFreewayBend = 100;      // the smallest radius planned for
constexpr double kPavedGrade = 0.14;
constexpr double kTightestPaved = 30;    // buses must be able to keep to their lane
constexpr double kTrackGrade = 0.4;
constexpr double kHikeGrade = 0.6;
constexpr double kRailGrade = 0.03;
constexpr double kSteepestRail = 0.05;
constexpr double kSteepestPaved = 0.24;  // a village that would need a steeper road past a freeway goes without
constexpr double kSteepestRamp = 0.16;
constexpr double kBridgeAbove = 5;       // higher than this over the ground, a road needs a bridge
constexpr double kTunnelBelow = 14;
constexpr double kUnderpass = 7;         // from the road below up to the freeway's surface
constexpr double kOverpass = 9;          // and from the freeway up to a road above it
constexpr double kOverWater = sea_level + 7;
constexpr double kOverRiver = 5;         // from a river's surface up to the road on a bridge
constexpr double kUnderRiver = 11;       // and from its bed down to the road in a tunnel
constexpr double kFootbridge = 2.5;
constexpr double kLevelCrossing = 36;    // the paved road is level this far either side of a junction, past the ramps
constexpr double kRampLane = 31;         // ramps meet the paved road this far from the freeway's middle
constexpr double kMerged = 17;           // nearer than this, a ramp is still part of the freeway
constexpr double kStreetMiddle = 0.5;    // city streets are an odd number of blocks wide
constexpr double kSecondStreet = 128;

// Slots in the table of remembered roads.
enum Made { kFreewayEast, kFreewaySouth, kPavedEast, kPavedSouth, kRailway, kGateRoad };

std::size_t nearest_point(const Highway& road, double x, double z) {
    std::size_t best = 0;
    double least = 1e18;
    for (std::size_t i = 0; i < road.points.size(); ++i) {
        const double d = std::hypot(road.points[i].x - x, road.points[i].z - z);
        if (d < least) {
            least = d;
            best = i;
        }
    }
    return best;
}

double steepest(const Highway& road) {
    double most = 0;
    for (std::size_t i = 1; i < road.points.size(); ++i) {
        const RoadPoint &p = road.points[i - 1], &q = road.points[i];
        most = std::max(most, std::abs(q.height - p.height) / std::max(0.1, q.travelled - p.travelled));
    }
    return most;
}

// From 0 to 1 at an even slope, but starting and stopping gently.
double ease(double t) {
    constexpr double kEnd = 0.12;
    t = clamp01(t);
    const double full = 1 - kEnd;
    if (t < kEnd) {
        return t * t / (2 * kEnd * full);
    }
    if (t > 1 - kEnd) {
        return 1 - (1 - t) * (1 - t) / (2 * kEnd * full);
    }
    return (t - kEnd / 2) / full;
}

// Points about a block apart along a line given by closely spaced ones.
std::vector<RoadPoint> evenly(const std::vector<RoadPoint>& dense) {
    std::vector<double> reached{0.0};
    for (std::size_t i = 1; i < dense.size(); ++i) {
        reached.push_back(reached.back() + std::hypot(dense[i].x - dense[i - 1].x, dense[i].z - dense[i - 1].z));
    }
    const int count = std::max(2, static_cast<int>(std::lround(reached.back())));
    std::vector<RoadPoint> out;
    std::size_t k = 0;
    for (int i = 0; i <= count; ++i) {
        const double want = reached.back() * i / count;
        while (k + 2 < dense.size() && reached[k + 1] < want) {
            ++k;
        }
        const double t = clamp01((want - reached[k]) / std::max(1e-9, reached[k + 1] - reached[k]));
        const RoadPoint &p = dense[k], &q = dense[k + 1];
        out.push_back({lerp(p.x, q.x, t), lerp(p.z, q.z, t), lerp(p.height, q.height, t), 0, 0, want, Carried::ground});
    }
    return out;
}

// The radius of the sharpest bend, measured over a few blocks as a long vehicle feels it.
double sharpest_bend(const std::vector<RoadPoint>& points) {
    constexpr std::size_t kSpan = 4;
    double least = 1e9;
    for (std::size_t i = kSpan; i + kSpan < points.size(); ++i) {
        const RoadPoint &a = points[i - kSpan], &b = points[i], &c = points[i + kSpan];
        const double px = b.x - a.x, pz = b.z - a.z, qx = c.x - b.x, qz = c.z - b.z;
        const double turned = std::abs(std::atan2(px * qz - pz * qx, px * qx + pz * qz));
        least = std::min(least, (std::hypot(px, pz) + std::hypot(qx, qz)) / 2 / std::max(1e-9, turned));
    }
    return least;
}

// What vehicles on each kind of road can turn within; a little more than they must have.
constexpr double wanted_bend(RoadKind kind) {
    switch (kind) {
        case RoadKind::freeway: return 80;
        case RoadKind::paved: return 34;
        case RoadKind::dirt: return 14;
        case RoadKind::path: return 6;
        case RoadKind::ramp: return 0;  // follows from its freeway
        case RoadKind::rail: return 150;
    }
    return 0;
}

double region_middle(int region) { return region * region_size + region_size / 2.0; }

}  // namespace

Atlas::Atlas(std::uint64_t seed)
    : world_seed_(seed), seed_(stream_seed(seed, "atlas")), land_(seed),
      rivers_(seed, [this](double x, double z) { return dry_ground(x, z); }, [this](double x, double z) { return near_city(x, z); }) {
    // The capital's river comes in over its northern edge, from a lake among the peaks.
    nature::Reach head{};
    constexpr double kFromX = 398, kFromZ = -80, kToX = 392, kToZ = 3;
    for (std::size_t i = 0; i < nature::Reach::kPoints; ++i) {
        const double t = static_cast<double>(i) / (nature::Reach::kPoints - 1);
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

bool Atlas::by_river(double x, double z, double margin) const {
    const auto here = rivers_.near(x, z);
    return here && here->out < margin;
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
    // Nothing changes near the capital, whose own plan joins the plain land.
    double freedom = smoothstep(24, 170, std::hypot(std::max(0.0, std::abs(x - kHalfCity) - kHalfCity), std::max(0.0, std::abs(z - kHalfCity) - kHalfCity)));
    // Cities are far enough apart that at most one is near.
    const int cx = kCityEvery * static_cast<int>(std::lround((x - kHalfCity) / (kCityEvery * region_size)));
    const int cz = kCityEvery * static_cast<int>(std::lround((z - kHalfCity) / (kCityEvery * region_size)));
    const auto site = city(cx, cz);
    if (site && site->character != Character::old_town) {
        double out = std::hypot(std::max(0.0, std::abs(x - site->x) - kHalfCity), std::max(0.0, std::abs(z - site->z) - kHalfCity));
        if (out < 2 * kCityBlend) {
            // Uneven, so that a city's shore is not a straight line.
            out *= 0.6 + 0.9 * fbm2(seed_ ^ 0x73, x / 110, z / 110, 2);
            height = lerp(height, site->ground, smoothstep(kCityBlend, 8, out));
            freedom *= smoothstep(8, 60, out);
        }
    }
    if (land_.volcano(x, z)) {
        freedom = 0;  // it has a shape of its own
    }
    return shape_relief(seed_, x, z, height, warmth(x, z), freedom);
}

double Atlas::warmth(double x, double z) const {
    // The capital's own weather is mild.
    const double away = smoothstep(500, 1100, std::hypot(x - kHalfCity, z - kHalfCity));
    const double warm = 0.5 + (fbm2(seed_ ^ 0x71, x / 1300, z / 1300, 3) - 0.5) * away;
    if (const auto fire = land_.volcano(x, z)) {
        // Warm rock on which no snow lies, and no desert either.
        return lerp(warm, std::clamp(warm, 0.44, 0.52), smoothstep(nature::Volcano::kFoot + 60, nature::Volcano::kFoot - 30, std::hypot(x - fire->x, z - fire->z)));
    }
    return warm;
}

Climate Atlas::climate(double x, double z) const {
    const double here = warmth(x, z) + 0.02 * (noise2(seed_ ^ 0x72, x / 9, z / 9) - 0.5);
    return here > kDryFrom ? Climate::dry : here < kColdFrom ? Climate::cold : Climate::mild;
}

std::optional<Village> Atlas::village(int region_x, int region_z) const {
    const auto [entry, is_new] = villages_.try_emplace({region_x, region_z});
    if (is_new) {
        entry->second = find_village(region_x, region_z);
    }
    return entry->second;
}

std::optional<Village> Atlas::find_village(int region_x, int region_z) const {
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
        // The roads to the cities next to it must not be too steep.
        bool reachable = true;
        for (const auto& [i, k] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
            if (!city(region_x + i, region_z + k)) {
                continue;
            }
            if (const auto gate = country_node(region_x + i, region_z + k, {x, z, 0})) {
                constexpr double kEven = 0.17;
                reachable = reachable && std::abs(gate->height - (low + high) / 2) < kEven * std::hypot(gate->x - x, gate->z - z);
            }
        }
        if (reachable && low > sea_level + 2 && high - low < 16 + attempt) {
            return Village{x, z, (low + high) / 2};
        }
    }
    return std::nullopt;
}

void Atlas::finish(Highway& road) const {
    const std::size_t n = road.points.size();
    road.x0 = road.z0 = 1e9;
    road.x1 = road.z1 = -1e9;
    for (std::size_t i = 0; i < n; ++i) {
        RoadPoint& p = road.points[i];
        const RoadPoint &before = road.points[i == 0 ? 0 : i - 1], &after = road.points[std::min(n - 1, i + 1)];
        const double length = std::hypot(after.x - before.x, after.z - before.z);
        p.along_x = (after.x - before.x) / length;
        p.along_z = (after.z - before.z) / length;
        p.slope = (after.height - before.height) / length;
        const double land = ground(p.x, p.z);
        const double over = p.height - land;
        const auto river = rivers_.near(p.x, p.z);
        const bool wet = land < sea_level + 1 || (river && river->out < half_width_of(road.kind) + 0.5);
        const bool below = river && wet && over < -kUnderRiver + 2;
        const bool drowned = river && wet && !below && p.height < river->level + 0.9;  // no way over or under: it cuts through behind walls
        p.carried = below || over < -kTunnelBelow ? Carried::tunnel : (over > kBridgeAbove || wet) && !drowned ? Carried::bridge : Carried::ground;
        constexpr double kMargin = 60;  // embankments reach this far
        road.x0 = std::min(road.x0, p.x - kMargin);
        road.z0 = std::min(road.z0, p.z - kMargin);
        road.x1 = std::max(road.x1, p.x + kMargin);
        road.z1 = std::max(road.z1, p.z + kMargin);
    }
    // Nobody digs a tunnel for a few blocks: short ones become cuttings.
    constexpr std::size_t kShortestTunnel = 26;
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t end = i;
        while (end < n && road.points[end].carried == Carried::tunnel) {
            ++end;
        }
        const bool under_water = std::any_of(road.points.begin() + static_cast<std::ptrdiff_t>(i), road.points.begin() + static_cast<std::ptrdiff_t>(end),
                                             [&](const RoadPoint& p) { return by_river(p.x, p.z, half_width_of(road.kind) + 0.5); });
        if (end > i && end - i < kShortestTunnel && !under_water) {
            for (std::size_t k = i; k < end; ++k) {
                road.points[k].carried = Carried::ground;
            }
        }
        i = std::max(i, end);
    }
}

Atlas::RoadPtr Atlas::lay(RoadKind kind, const std::vector<Knot>& knots, const Profile& profile, std::uint64_t noise, double bend) const {
    std::vector<RoadPoint> dense;
    for (std::size_t k = 0; k + 1 < knots.size(); ++k) {
        const Knot &a = knots[k], &b = knots[k + 1];
        const double length = std::hypot(b.x - a.x, b.z - a.z);
        const double ax = (b.x - a.x) / length, az = (b.z - a.z) / length;
        const bool free_start = a.along_x == 0 && a.along_z == 0, free_end = b.along_x == 0 && b.along_z == 0;
        const auto draw = [&](double wander, double pull, double turn) {
            const double c = std::cos(turn), s = std::sin(turn);
            const double tax = free_start ? ax * c - az * s : a.along_x, taz = free_start ? az * c + ax * s : a.along_z;
            const double tbx = free_end ? ax * c - az * s : b.along_x, tbz = free_end ? az * c + ax * s : b.along_z;
            std::vector<RoadPoint> line;
            const int steps = static_cast<int>(length * 3) + 1;
            for (int i = 0; i <= steps; ++i) {
                const double t = static_cast<double>(i) / steps, u = 1 - t;
                const double ha = u * u * (1 + 2 * t), hb = t * t * (3 - 2 * t), ga = length * pull * t * u * u, gb = -length * pull * t * t * u;
                // Between its fixed places the road also wanders a little.
                const double side = 2 * wander * (fbm2(noise + k, t * length / 190, 0.5, 2) - 0.5) * std::pow(std::sin(t * std::numbers::pi), 2);
                line.push_back({ha * a.x + hb * b.x + ga * tax + gb * tbx - az * side, ha * a.z + hb * b.z + ga * taz + gb * tbz + ax * side, 0, 0, 0, 0, Carried::ground});
            }
            return line;
        };
        // The first shape tried is the one with most character. Where it bends too sharply it is drawn again, straighter
        // or with wider turns, and by arriving from another side where the direction is free.
        std::vector<RoadPoint> best = draw(bend, 1, 0);
        double widest = sharpest_bend(evenly(best));
        if (widest < wanted_bend(kind)) {
            constexpr std::array kWander{1.0, 0.5, 0.0};
            constexpr std::array kPull{1.0, 0.8, 1.25, 0.6, 1.5};
            constexpr std::array kTurn{0.0, 0.3, -0.3, 0.6, -0.6, 0.9, -0.9, 1.3, -1.3, 1.7, -1.7};
            for (const double turn : kTurn) {
                for (const double wander : kWander) {
                    for (const double pull : kPull) {
                        if (widest >= wanted_bend(kind) || (turn != 0 && !free_start && !free_end)) {
                            continue;
                        }
                        std::vector<RoadPoint> other = draw(bend * wander, pull, turn);
                        if (const double radius = sharpest_bend(evenly(other)); radius > widest) {
                            widest = radius;
                            best = std::move(other);
                        }
                    }
                }
            }
        }
        dense.insert(dense.end(), best.begin() + (k == 0 ? 0 : 1), best.end());
    }
    auto road = std::make_shared<Highway>();
    road->kind = kind;
    road->points = evenly(dense);

    // Follow the land smoothly, clear of the sea.
    const std::size_t n = road->points.size();
    const std::size_t smoothing = kind == RoadKind::freeway || kind == RoadKind::rail ? 40 : kind == RoadKind::paved ? 12 : 4;
    std::vector<double> land(n), sums(n + 1, 0.0), h(n);
    for (std::size_t i = 0; i < n; ++i) {
        land[i] = ground(road->points[i].x, road->points[i].z);
        sums[i + 1] = sums[i] + land[i];
    }
    constexpr double kNone = 1e9;
    std::vector<double> highest(n, kNone), lowest(n, -kNone), over_river(n, -kNone), under_river(n, kNone);
    for (std::size_t i = 0; i < n; ++i) {
        const RoadPoint& p = road->points[i];
        const std::size_t a = i < smoothing ? 0 : i - smoothing, b = std::min(n, i + smoothing + 1);
        h[i] = std::max((sums[b] - sums[a]) / static_cast<double>(b - a), land[i] < sea_level + 1 ? kOverWater : sea_level + 2.0);
        for (const RoadPtr& above : profile.pass_under) {
            if (p.x < above->x0 || p.x > above->x1 || p.z < above->z0 || p.z > above->z1) {
                continue;
            }
            for (const RoadPoint& q : above->points) {
                if (std::hypot(p.x - q.x, p.z - q.z) < half_width_of(RoadKind::freeway) + half_width_of(kind) + 2) {
                    h[i] = std::min(h[i], std::floor(q.height) - kUnderpass);
                }
            }
        }
        if (const auto river = rivers_.near(p.x, p.z)) {
            const double beside = river->out - half_width_of(kind);
            const double clear = kind == RoadKind::dirt || kind == RoadKind::path ? kFootbridge : kOverRiver;
            over_river[i] = beside < 1 ? river->level + clear : beside < 6 ? river->level + 1.5 : -kNone;
            if (beside < 1) {
                const double half = half_width_of(kind);
                under_river[i] = std::min({land[i], ground(p.x + half, p.z), ground(p.x - half, p.z), ground(p.x, p.z + half), ground(p.x, p.z - half)}) - kUnderRiver;
            }
        }
        if (const auto pin = profile.pins ? profile.pins(p.x, p.z) : std::nullopt) {
            highest[i] = lowest[i] = *pin;
        }
    }
    // A wide road is level where it meets a city's street, so both sides of it arrive at the same height.
    const std::size_t level = kind == RoadKind::freeway ? 4 : 1;
    for (std::size_t i = 0; i < level; ++i) {
        highest[i] = lowest[i] = profile.from;
        highest[n - 1 - i] = lowest[n - 1 - i] = profile.to;
    }

    double grade = profile.grade, gentleness = profile.gentle.empty() ? 1 : 0.35;
    std::vector<bool> gentle(n, false);
    for (std::size_t i = 0; i < n; ++i) {
        gentle[i] = std::ranges::any_of(profile.gentle, [&](const Knot& k) { return std::hypot(road->points[i].x - k.x, road->points[i].z - k.z) < profile.gentle_reach; });
    }
    const auto spread = [&](std::vector<double>& of, auto better) {
        const auto step = [&](std::size_t i) { return grade * (gentle[i] ? gentleness : 1); };
        for (std::size_t i = 1; i < n; ++i) {
            of[i] = better(of[i], of[i - 1], step(i));
        }
        for (std::size_t i = n - 1; i-- > 0;) {
            of[i] = better(of[i], of[i + 1], step(i + 1));
        }
    };
    // A road crosses a river above it or, where it is far below anyway, in a tunnel under its bed. Never in between.
    const auto possible = [&](std::vector<double> high, std::vector<double> low, double steeper) {
        const double step = profile.grade * steeper;
        for (std::size_t i = 1; i < n; ++i) {
            high[i] = std::min(high[i], high[i - 1] + step);
            low[i] = std::max(low[i], low[i - 1] - step);
        }
        for (std::size_t i = n - 1; i-- > 0;) {
            high[i] = std::min(high[i], high[i + 1] + step);
            low[i] = std::max(low[i], low[i + 1] - step);
        }
        return std::ranges::equal(low, high, [](double a, double b) { return a <= b + 1e-9; });
    };
    constexpr double kSteeper = 1.3, kSteepest = 1.7;
    const bool always = !possible(highest, lowest, kSteepest);  // too steep already; then rivers do not matter
    std::vector<double> likely = highest;
    spread(likely, [](double mine, double next, double step) { return std::min(mine, next + step); });
    for (std::size_t from = 0; from < n && !always; ++from) {
        if (under_river[from] >= kNone) {
            continue;
        }
        std::size_t end = from;
        double up = -kNone, down = kNone, natural = 0;
        for (; end < n && under_river[end] < kNone; ++end) {
            up = std::max(up, over_river[end]);
            down = std::min(down, under_river[end]);
            natural += std::min(h[end], likely[end]);
        }
        natural /= static_cast<double>(end - from);
        const bool over_first = natural > (up + down) / 2;
        // First with room to spare; if that is too steep, as close to the water as can be.
        bool settled = false;
        for (const auto& [steeper, closer] : {std::pair{kSteeper, 0.0}, {kSteeper, 1.0}, {kSteepest, 1.0}}) {
            for (const bool over : {over_first, !over_first}) {
                if (settled || (!over && (down < sea_level + 1 || kind == RoadKind::path || kind == RoadKind::dirt))) {
                    continue;
                }
                constexpr double kLowBridge = 2.5, kThinRoof = 1.8;  // what can be saved above the water and below the bed
                std::vector<double> high = highest, low = lowest;
                for (std::size_t i = from; i < end; ++i) {
                    if (over) {
                        low[i] = std::max(low[i], over_river[i] - closer * kLowBridge);
                    } else {
                        high[i] = std::min(high[i], under_river[i] + closer * kThinRoof);
                    }
                }
                if (possible(high, low, steeper)) {
                    highest = std::move(high);
                    lowest = std::move(low);
                    settled = true;
                }
            }
        }
        if (highest[from] < over_river[from]) {
            std::fill(over_river.begin() + static_cast<std::ptrdiff_t>(from), over_river.begin() + static_cast<std::ptrdiff_t>(end), -kNone);
        }
        from = end - 1;
    }
    // Every fixed height limits how high and how low the road can be near it. Where two of them are too close for the
    // wanted slope, the whole road gets the smallest slope that joins them.
    std::vector<double> top, floor_;
    for (;; grade *= 1.05) {
        constexpr double kStopBeingGentle = 1.75;
        if (grade > profile.grade * kStopBeingGentle && gentleness < 1) {
            grade = profile.grade;
            gentleness = gentleness < 0.5 ? 0.65 : 1;
        }
        top = highest;
        floor_ = lowest;
        spread(top, [](double mine, double next, double step) { return std::min(mine, next + step); });
        spread(floor_, [](double mine, double next, double step) { return std::max(mine, next - step); });
        bool fits = true;
        for (std::size_t i = 0; i < n; ++i) {
            fits = fits && floor_[i] <= top[i] + 1e-9;
        }
        if (fits) {
            break;
        }
    }
    // Bridges over rivers are high enough where the fixed heights allow it, and the road climbs to them in time.
    spread(over_river, [](double mine, double next, double step) { return std::max(mine, next - step); });
    for (std::size_t i = 0; i < n; ++i) {
        h[i] = std::max(h[i], over_river[i]);
    }
    spread(h, [](double mine, double next, double step) { return std::min(mine, next + step); });
    for (std::size_t i = 0; i < n; ++i) {
        road->points[i].height = std::clamp(h[i], std::min(floor_[i], top[i]), top[i]);
    }
    finish(*road);
    return road;
}

CapitalGate Atlas::capital_gate(bool east) const {
    const auto [entry, is_new] = gates_.try_emplace(east);
    if (is_new) {
        // The old town's plan decides where its gate roads end and how high they are there.
        const CityPlan plan = plan_city(land_, world_seed_);
        entry->second = {east ? region_size : 0.0, 330.5, std::floor(ground(east ? region_size : 0.0, 330.5))};
        for (int i = 0; i < 40; ++i) {
            const int x = east ? region_size - 1 - i : i;
            int first = -1, last = -1;
            for (int z = 300; z < 370; ++z) {
                if (plan.use(x, z) == Use::main_road) {
                    first = first < 0 ? z : first;
                    last = z;
                }
            }
            // The road's end is round; wait for its full width.
            if (first >= 0 && last - first >= 6) {
                entry->second = {static_cast<double>(east ? x + 1 : x), (first + last + 1) / 2.0, std::floor(plan.height(x, (first + last) / 2))};
                break;
            }
        }
    }
    return entry->second;
}

// The crossing lies level with the village, the rest area at the other end.
Atlas::Stops Atlas::stops(int region_x, int region_z, bool east) const {
    constexpr double kRoomForRamps = 165, kRestFromEnd = 111;
    const double start = region_z == 0 && region_x == 1 ? kCapitalParking : 0, end = region_size - (region_z == 0 && region_x == -1 ? kCapitalParking : 0);
    const auto near = village(region_x, region_z);
    const double wanted = near ? (east ? near->x - region_x * region_size : near->z - region_z * region_size) : hash_at(seed_, region_x, 8, region_z) % 2 == 0 ? 0 : region_size;
    const double crossing = std::clamp(wanted, start + kRoomForRamps, end - kRoomForRamps);
    return {crossing, crossing < kHalfCity ? region_size - kRestFromEnd : kRestFromEnd};
}

// Freeways bend gently from city to city, but run due east or south where a paved road crosses and where people rest.
Atlas::RoadPtr Atlas::freeway(int region_x, int region_z, bool east) const {
    const auto [entry, is_new] = made_.try_emplace({{region_x, region_z}, east ? kFreewayEast : kFreewaySouth});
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
    // Along the freeway from the corner of the region it crosses, and across it.
    const double corner_x = (region_x + (east ? 1 : 0)) * region_size, corner_z = (region_z + (east ? 0 : 1)) * region_size;
    const auto place = [&](double along, double across) {
        return east ? Knot{corner_x + along, corner_z + across, 1, 0} : Knot{corner_x + across, corner_z + along, 0, 1};
    };
    double start = 0, end = region_size, start_across = kHalfCity + kStreetMiddle, end_across = start_across;
    double from_height = from->ground, to_height = to->ground;
    if (old(*from)) {
        const CapitalGate gate = capital_gate(true);
        start = kCapitalParking;
        start_across = gate.z;
        from_height = gate.height;
    }
    if (old(*to)) {
        const CapitalGate gate = capital_gate(false);
        end = region_size - kCapitalParking;
        end_across = gate.z;
        to_height = gate.height;
    }
    Rng rng(hash_at(seed_, region_x, east ? 2 : 3, region_z));
    const auto [crossing, rest] = stops(region_x + (east ? 1 : 0), region_z + (east ? 0 : 1), east);
    const bool early = crossing < rest;
    // It runs straight through a rest area. By the capital there is none, and only the place itself counts.
    const double straight = start == 0 && end == region_size ? kServiceHalf + 6 : 0;
    // Three bends: from one city to the first stop, on to the second, and into the other city. A bend of length L that
    // moves the road sideways by d has a radius of L * L / 6d, so each gets its share of the way by the square of its length.
    const double first = early ? crossing : rest - straight, first_end = early ? crossing : rest + straight;
    const double second = early ? rest - straight : crossing, second_end = early ? rest + straight : crossing;
    const std::array lengths{first - start, second - first_end, end - second_end};
    const double squares = lengths[0] * lengths[0] + lengths[1] * lengths[1] + lengths[2] * lengths[2];
    std::array<double, 3> room{};  // how much further each may still move it
    for (std::size_t i = 0; i < room.size(); ++i) {
        const double square = lengths[i] * lengths[i];
        room[i] = std::max(0.0, square / (6 * kFreewayBend) - std::abs(end_across - start_across) * square / squares);
    }
    const auto across_at = [&](double share, double most) { return lerp(start_across, end_across, share) + rng.range(-most, most); };
    const double first_across = across_at(lengths[0] * lengths[0] / squares, std::min({40.0, room[0], room[1] / 2}));
    const double second_across = across_at(1 - lengths[2] * lengths[2] / squares, std::min({40.0, room[1] / 2, room[2]}));
    const double across_crossing = early ? first_across : second_across, rest_across = early ? second_across : first_across;
    std::vector<Knot> knots{place(start, start_across), place(first, first_across)};
    if (first_end > first) {
        knots.push_back(place(first_end, first_across));
    }
    knots.push_back(place(second, second_across));
    if (second_end > second) {
        knots.push_back(place(second_end, second_across));
    }
    knots.push_back(place(end, end_across));
    entry->second = lay(RoadKind::freeway, knots, {from_height, to_height, kFreewayGrade, {}, {}, {place(crossing, across_crossing), place(rest, rest_across)}, 130}, 0, 0);
    return entry->second;
}

std::optional<Atlas::Through> Atlas::through(int region_x, int region_z) const {
    const auto odd = [](int v) { return v % kCityEvery != 0; };
    if (odd(region_x) == odd(region_z)) {
        return std::nullopt;
    }
    const bool east = odd(region_x);
    RoadPtr road = east ? freeway(region_x - 1, region_z, true) : freeway(region_x, region_z - 1, false);
    if (!road) {
        return std::nullopt;
    }
    Through found{road, east};
    const double corner = (east ? region_x : region_z) * region_size;
    const auto place = village(region_x, region_z);
    const auto along = [&](std::size_t i) { return (east ? road->points[i].x : road->points[i].z) - corner; };
    if (place) {
        found.village_side = (east ? place->z : place->x) - (east ? region_z : region_x) * region_size < kHalfCity ? -1 : 1;
    }
    const auto at = [&](double wanted) {
        std::size_t best = 0;
        for (std::size_t i = 0; i < road->points.size(); ++i) {
            if (std::abs(along(i) - wanted) < std::abs(along(best) - wanted)) {
                best = i;
            }
        }
        return best;
    };
    const Stops wanted = stops(region_x, region_z, east);
    found.crossing = at(wanted.crossing);
    found.rest = at(wanted.rest);
    return found;
}

std::optional<Atlas::Crossing> Atlas::crossing(const Through& freeway) const {
    const RoadPoint& q = freeway.road->points[freeway.crossing];
    const int region_x = static_cast<int>(std::floor(q.x / region_size)), region_z = static_cast<int>(std::floor(q.z / region_size));
    const auto place = village(region_x, region_z);
    if (!place) {
        return std::nullopt;
    }
    const auto other = country_node(region_x - (freeway.east ? 0 : freeway.village_side), region_z - (freeway.east ? freeway.village_side : 0), {place->x, place->z, 0});
    if (!other) {
        return std::nullopt;
    }
    const double surface = std::floor(q.height), land = ground(q.x, q.z);
    const auto slope_for = [&](double height) {
        const auto to = [&](double x, double z, double h) { return std::abs(h - height) / std::max(20.0, std::hypot(x - q.x, z - q.z) - kLevelCrossing); };
        return std::max(to(place->x, place->z, place->ground), to(other->x, other->z, other->height));
    };
    const Crossing under{false, std::round(std::clamp(land, surface - kUnderpass - 3, surface - kUnderpass))};
    const Crossing over{true, std::round(q.carried == Carried::tunnel ? std::max(surface + kOverpass, land) : surface + kOverpass)};
    const bool dry = under.height > sea_level + 1;
    const Crossing& wanted = land > surface + 3 || !dry ? over : under;
    const Crossing& second = &wanted == &over ? under : over;
    const Crossing& best = slope_for(wanted.height) > kPavedGrade && (second.over || dry) && slope_for(second.height) < slope_for(wanted.height) ? second : wanted;
    return slope_for(best.height) > kSteepestPaved ? std::nullopt : std::optional(best);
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
        const double dx = towards.x - site->x, dz = towards.z - site->z;
        const double side = kStreetMiddle + ((std::abs(dx) > std::abs(dz) ? dz : dx) > 0 ? kSecondStreet : -kSecondStreet);
        if (std::abs(dx) > std::abs(dz)) {
            return Node{site->x + (dx > 0 ? kHalfCity : -kHalfCity), site->z + side, static_cast<double>(site->ground), dx > 0 ? 1.0 : -1.0, 0};
        }
        return Node{site->x + side, site->z + (dz > 0 ? kHalfCity : -kHalfCity), static_cast<double>(site->ground), 0, dz > 0 ? 1.0 : -1.0};
    }
    const auto place = village(region_x, region_z);
    return place ? std::optional(Node{place->x, place->z, place->ground}) : std::nullopt;
}

Atlas::RoadPtr Atlas::country_road(int region_x, int region_z, bool east) const {
    const auto [entry, is_new] = made_.try_emplace({{region_x, region_z}, east ? kPavedEast : kPavedSouth});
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
    if (!a || !b) {
        return nullptr;
    }
    std::vector<Knot> knots{{a->x, a->z, a->away_x, a->away_z}, {b->x, b->z, -b->away_x, -b->away_z}};
    Profile profile{a->height, b->height, kPavedGrade, {}, freeways_near(region_x, region_z)};

    // Does it leave a region past that region's freeway, on the side away from the village?
    std::optional<Through> past;
    int home_x = region_x, home_z = region_z;
    if (const auto near = through(region_x, region_z); near && near->east != east && near->village_side < 0) {
        past = near;
    } else if (const auto far = through(other_x, other_z); far && far->east != east && far->village_side > 0) {
        past = far;
        home_x = other_x;
        home_z = other_z;
    }
    if (past) {
        const auto how = crossing(*past);
        if (!how) {
            return nullptr;
        }
        const RoadPoint q = past->road->points[past->crossing];
        const double dx = east ? 1 : 0, dz = east ? 0 : 1;
        // Straight across the freeway, and over the railway beyond it if there is one.
        double before = 44, after = 44;
        const RoadPtr rails = railway(home_x, home_z);
        double rail_height = 0, rail_across = 0;
        if (rails) {
            const RoadPoint& r = rails->points[nearest_point(*rails, q.x, q.z)];
            rail_height = r.height;
            rail_across = east ? r.x : r.z;
            (past->village_side < 0 ? after : before) = std::abs(rail_across - (east ? q.x : q.z)) + 14;
        }
        knots.insert(knots.begin() + 1, {Knot{q.x - dx * before, q.z - dz * before, dx, dz}, Knot{q.x + dx * after, q.z + dz * after, dx, dz}});
        std::erase(profile.pass_under, past->road);
        const double level = how->height;
        profile.pins = [=](double x, double z) -> std::optional<double> {
            if (std::hypot(x - q.x, z - q.z) <= kLevelCrossing) {
                return level;
            }
            constexpr double kAcrossRails = half_width_of(RoadKind::rail) + 2;
            const bool here = rails && std::abs(east ? z - q.z : x - q.x) < 20;
            return here && std::abs((east ? x : z) - rail_across) <= kAcrossRails ? std::optional(rail_height) : std::nullopt;
        };
    }
    const double length = std::hypot(a->x - b->x, a->z - b->z);
    const RoadPtr road = lay(RoadKind::paved, knots, profile, hash_at(seed_, region_x, east ? 4 : 5, region_z), std::min(past ? 14.0 : 40.0, length / 7));
    if (steepest(*road) > kSteepestPaved * 1.05 || sharpest_bend(road->points) < kTightestPaved) {
        return nullptr;
    }
    if (past && crossing(*past)->over) {
        // The freeway's cutting opens under it, however high the land was before.
        const RoadPoint& q = past->road->points[past->crossing];
        auto changed = std::make_shared<Highway>(*road);
        for (RoadPoint& p : changed->points) {
            const double depth = p.height - q.height;
            if (std::hypot(p.x - q.x, p.z - q.z) < std::min(28.0, half_width_of(RoadKind::freeway) + 2 + depth / 0.62) && q.carried != Carried::tunnel) {
                p.carried = Carried::bridge;
            }
        }
        entry->second = changed;
    } else {
        entry->second = road;
    }
    return entry->second;
}

// Between two modern cities, beside the freeway and on the far side from the village. It ends in a station at each
// city's edge, where the second street comes out.
Atlas::RoadPtr Atlas::railway(int region_x, int region_z) const {
    const auto [entry, is_new] = made_.try_emplace({{region_x, region_z}, kRailway});
    if (!is_new) {
        return entry->second;
    }
    const auto beside = through(region_x, region_z);
    if (!beside) {
        return nullptr;
    }
    const auto from = beside->east ? city(region_x - 1, region_z) : city(region_x, region_z - 1);
    const auto to = beside->east ? city(region_x + 1, region_z) : city(region_x, region_z + 1);
    if (from->character == Character::old_town || to->character == Character::old_town) {
        return nullptr;
    }
    const int side = beside->village_side != 0 ? -beside->village_side : hash_at(seed_, region_x, 9, region_z) % 2 == 0 ? 1 : -1;
    const double corner_x = region_x * region_size, corner_z = region_z * region_size;
    const double across = kHalfCity + kStreetMiddle + side * kSecondStreet;
    const auto place = [&](double along) {
        return beside->east ? Knot{corner_x + along, corner_z + across, 1, 0} : Knot{corner_x + across, corner_z + along, 0, 1};
    };
    const double from_height = from->ground, to_height = to->ground;
    constexpr int kLevelAtStation = 84;
    if (std::abs(from_height - to_height) / (region_size - 2 * kLevelAtStation) > kSteepestRail) {
        return nullptr;
    }
    const auto pins = [=, east = beside->east](double x, double z) -> std::optional<double> {
        const double along = east ? x - corner_x : z - corner_z;
        return along < kLevelAtStation ? std::optional(from_height) : along > region_size - kLevelAtStation ? std::optional(to_height) : std::nullopt;
    };
    const RoadPtr road = lay(RoadKind::rail, {place(kStationForecourt), place(region_size - kStationForecourt)}, {from_height, to_height, kRailGrade, pins, {}}, 0, 0);
    // The village's road to the far side meets the rails on the level; both must be able to.
    if (const auto how = crossing(*beside)) {
        const RoadPoint& q = beside->road->points[beside->crossing];
        const RoadPoint& r = road->points[nearest_point(*road, q.x, q.z)];
        const double room = std::hypot(r.x - q.x, r.z - q.z) - kLevelCrossing - half_width_of(RoadKind::rail) - 3;
        if (std::abs(r.height - how->height) / room > kPavedGrade || r.carried == Carried::tunnel) {
            return nullptr;
        }
    }
    // Stations lie in the open, in a cutting if need be, but not in a gorge.
    auto open = std::make_shared<Highway>(*road);
    for (std::size_t i = 0; i < open->points.size(); ++i) {
        RoadPoint& p = open->points[i];
        if (std::min(i, open->points.size() - 1 - i) < static_cast<std::size_t>(kLevelAtStation) && p.carried == Carried::tunnel) {
            constexpr double kGorge = 34;
            if (ground(p.x, p.z) - p.height > kGorge) {
                return nullptr;
            }
            p.carried = Carried::ground;
        }
    }
    entry->second = open;
    return entry->second;
}

// Beside the freeway for a while, then down (or up) to the paved road. Follows the freeway's own bends.
Atlas::RoadPtr Atlas::ramp(const RoadSpot& freeway, const RoadSpot& paved, int travel, bool leaving, double longest) const {
    const auto& line = freeway.road->points;
    const auto n = static_cast<double>(line.size());
    const double level = paved.road->points[paved.point].height;
    // The paved road winds a little, so it need not lie exactly where the freeway is crossed. The ramp starts in its middle.
    const RoadPoint &nominal = line[freeway.point], &meets = paved.road->points[paved.point];
    const double begin = travel * (leaving ? -1 : 1) * ((meets.x - nominal.x) * nominal.along_x + (meets.z - nominal.z) * nominal.along_z);
    constexpr double kBesidePaved = 26, kDiverge = 88;  // it swings out over this length, then runs beside the freeway to the paved road
    for (const double length : {105.0, 117.0, 129.0, 145.0, 160.0}) {
        if (length > longest) {
            break;
        }
        const double first = static_cast<double>(freeway.point) + travel * (leaving ? -length : 0.0), last = first + travel * length;
        if (std::min(first, last) < 3 || std::max(first, last) > n - 4) {
            break;
        }
        const auto lane = [&](double away) { return lerp(kRampLane, kOuterLane, smoothstep(std::max(kBesidePaved, length - kDiverge), length, away)); };
        double split = length;  // where it stops being part of the freeway
        while (lane(split) < kMerged) {
            split -= 0.5;
        }
        const auto on_freeway = [&](double away) {
            const double at = static_cast<double>(freeway.point) + travel * (leaving ? -away : away);
            const auto i = std::min(line.size() - 2, static_cast<std::size_t>(at));
            const double t = at - static_cast<double>(i);
            const RoadPoint &p = line[i], &q = line[i + 1];
            return RoadPoint{lerp(p.x, q.x, t), lerp(p.z, q.z, t), lerp(p.height, q.height, t), lerp(p.along_x, q.along_x, t), lerp(p.along_z, q.along_z, t), 0, Carried::ground};
        };
        const double split_height = on_freeway(split).height;
        // Listed from the paved road outwards. The slope counts blocks along the ramp itself, which is shorter than
        // the freeway on the inside of a bend.
        std::vector<RoadPoint> dense;
        double on_ramp = 0;
        for (double away = begin; away <= length; away += 0.5) {
            RoadPoint p = on_freeway(away);
            const double out = travel * lane(away);
            p.x -= p.along_z * out;
            p.z += p.along_x * out;
            on_ramp += dense.empty() ? 0 : std::hypot(p.x - dense.back().x, p.z - dense.back().z);
            p.travelled = on_ramp;
            dense.push_back(p);
        }
        const double loose = dense[static_cast<std::size_t>((split - begin) * 2)].travelled;
        for (RoadPoint& p : dense) {
            if (p.travelled < loose) {
                constexpr double kAtPaved = half_width_of(RoadKind::paved) + 2;
                p.height = lerp(level, split_height, ease((p.travelled - kAtPaved) / (loose - kAtPaved)));
            }
        }
        if (leaving) {
            std::ranges::reverse(dense);
        }
        auto road = std::make_shared<Highway>();
        road->kind = RoadKind::ramp;
        road->points = evenly(dense);
        finish(*road);
        if (steepest(*road) > kSteepestRamp) {
            continue;
        }
        for (const RoadPoint& p : road->points) {
            if (p.carried == Carried::tunnel || ground(p.x, p.z) < sea_level + 1 || by_river(p.x, p.z, half_width_of(RoadKind::ramp) + 2)) {
                return nullptr;
            }
        }
        const RoadSpot on{freeway.road, static_cast<std::size_t>(leaving ? first : last)};
        road->from = leaving ? on : paved;
        road->to = leaving ? paved : on;
        return road;
    }
    return nullptr;
}

Atlas::RoadPtr Atlas::service_lane(const RoadSpot& freeway, int travel) const {
    const auto& line = freeway.road->points;
    const RoadPoint& middle = line[freeway.point];
    constexpr int kLength = 106;  // half of it
    if (freeway.point < kLength + 3 || freeway.point + kLength + 4 > line.size()) {
        return nullptr;
    }
    const double level = std::floor(middle.height);
    // The land must be dry and not far above or below.
    for (int along = -static_cast<int>(kServiceHalf); along <= static_cast<int>(kServiceHalf); along += 25) {
        for (double out = kServiceLane; out <= kServiceFar; out += 14) {
            const double land = ground(middle.x + middle.along_x * along - middle.along_z * travel * out, middle.z + middle.along_z * along + middle.along_x * travel * out);
            if (land < sea_level + 2 || std::abs(land - level) > 17 || by_river(middle.x + middle.along_x * along - middle.along_z * travel * out, middle.z + middle.along_z * along + middle.along_x * travel * out, 8)) {
                return nullptr;
            }
        }
    }
    const auto lane = [](double away) { return lerp(kServiceLane, kOuterLane, smoothstep(kServiceHalf + 2, kLength, away)); };
    double split = kLength;
    while (lane(split) < kMerged) {
        split -= 0.5;
    }
    std::vector<RoadPoint> dense;
    for (int along = -kLength; along <= kLength; ++along) {
        const std::size_t at = freeway.point + static_cast<std::size_t>(travel * along + kLength) - static_cast<std::size_t>(kLength);
        RoadPoint p = line[at];
        const double away = std::abs(along);
        if (away < split) {
            const std::size_t beside = freeway.point + static_cast<std::size_t>(travel * std::copysign(split, along) + kLength) - static_cast<std::size_t>(kLength);
            p.height = lerp(level, line[beside].height, ease((away - kServiceHalf) / (split - kServiceHalf)));
        }
        const double out = travel * lane(away);
        p.x -= p.along_z * out;
        p.z += p.along_x * out;
        dense.push_back(p);
    }
    auto road = std::make_shared<Highway>();
    road->kind = RoadKind::ramp;
    road->points = evenly(dense);
    finish(*road);
    if (steepest(*road) > kSteepestRamp) {
        return nullptr;
    }
    for (std::size_t i = freeway.point - kLength; i <= freeway.point + kLength; ++i) {
        if (line[i].carried == Carried::tunnel) {
            return nullptr;
        }
    }
    // The rest area's own ground is levelled to carry the lane.
    for (RoadPoint& p : road->points) {
        if (std::hypot(p.x - middle.x, p.z - middle.z) < std::hypot(kServiceHalf, kServiceLane)) {
            p.carried = Carried::ground;
        }
    }
    const auto end = [&](int along) { return RoadSpot{freeway.road, static_cast<std::size_t>(static_cast<int>(freeway.point) + travel * along)}; };
    road->from = end(-kLength);
    road->to = end(kLength);
    return road;
}

// Four ramps of the interchange, then the lanes through the rest area; all of them can be null.
std::vector<Atlas::RoadPtr> Atlas::ramps(int region_x, int region_z) const {
    const auto [entry, is_new] = ramps_.try_emplace({region_x, region_z});
    if (!is_new) {
        return entry->second;
    }
    std::vector<RoadPtr>& found = entry->second;
    found.assign(6, nullptr);
    const auto freeway = through(region_x, region_z);
    if (!freeway) {
        return found;
    }
    const bool capital = std::abs(region_x) == 1 && region_z == 0;
    if (!capital && unit_at(seed_, region_x, 10, region_z) < 0.8) {
        for (const int travel : {1, -1}) {
            found[travel > 0 ? 4 : 5] = service_lane({freeway->road, freeway->rest}, travel);
        }
    }
    if (const auto how = crossing(*freeway)) {
        const bool forwards = freeway->village_side < 0;
        const RoadPtr paved = freeway->east ? country_road(region_x, region_z - (forwards ? 0 : 1), false) : country_road(region_x - (forwards ? 0 : 1), region_z, true);
        const RoadPoint& q = freeway->road->points[freeway->crossing];
        if (paved) {
            const RoadSpot on{freeway->road, freeway->crossing};
            for (std::size_t i = 0; i < 4; ++i) {
                const int travel = i < 2 ? 1 : -1;
                const RoadPtr& road = paved;
                const RoadSpot meets{road, nearest_point(*road, q.x - q.along_z * travel * kRampLane, q.z + q.along_x * travel * kRampLane)};
                // Ramps towards the rest area must end before its own lanes begin.
                const bool ahead = (travel > 0) == (i % 2 == 1), rest_ahead = freeway->rest > freeway->crossing;
                constexpr double kAnyLength = 1000, kBeforeRest = 130;
                found[i] = ramp(on, meets, travel, i % 2 == 0, ahead == rest_ahead && (found[4] || found[5]) ? kBeforeRest : kAnyLength);
            }
            if (std::ranges::any_of(found.begin(), found.begin() + 4, [](const RoadPtr& road) { return road == nullptr; })) {
                std::fill_n(found.begin(), 4, nullptr);
            }
        }
    }
    return found;
}

std::optional<Interchange> Atlas::junction(int region_x, int region_z) const {
    const auto freeway = through(region_x, region_z);
    const auto how = freeway ? crossing(*freeway) : std::nullopt;
    if (!how) {
        return std::nullopt;
    }
    const bool forwards = freeway->village_side < 0;
    const RoadPtr paved = freeway->east ? country_road(region_x, region_z - (forwards ? 0 : 1), false) : country_road(region_x - (forwards ? 0 : 1), region_z, true);
    if (!paved) {
        return std::nullopt;
    }
    // The paved road winds a little, so the roads meet some blocks from where that was planned. Going from one road to
    // the nearest point of the other and back soon ends where they cross.
    std::size_t on_freeway = freeway->crossing, on_paved = 0;
    for (int round = 0; round < 8; ++round) {
        const RoadPoint& q = freeway->road->points[on_freeway];
        on_paved = nearest_point(*paved, q.x, q.z);
        const RoadPoint& p = paved->points[on_paved];
        on_freeway = nearest_point(*freeway->road, p.x, p.z);
    }
    Interchange found{{freeway->road, on_freeway}, {paved, on_paved}, how->over};
    const std::vector<RoadPtr> all = ramps(region_x, region_z);
    std::copy_n(all.begin(), 4, found.ramps.begin());
    return found;
}

std::optional<ServiceArea> Atlas::service_area(int region_x, int region_z) const {
    const std::vector<RoadPtr> all = ramps(region_x, region_z);
    if (!all[4] && !all[5]) {
        return std::nullopt;
    }
    const auto freeway = through(region_x, region_z);
    return ServiceArea{{freeway->road, freeway->rest}, {all[4], all[5]}};
}

// Dirt tracks to the farms and footpaths into the hills, all within the village's own region.
std::vector<Atlas::RoadPtr> Atlas::tracks(int region_x, int region_z) const {
    const auto [entry, is_new] = tracks_.try_emplace({region_x, region_z});
    std::vector<RoadPtr>& found = entry->second;
    const auto place = village(region_x, region_z);
    if (!is_new || !place) {
        return found;
    }
    std::vector<Sight>& sights = sights_[{region_x, region_z}];
    const auto freeway = through(region_x, region_z);
    constexpr double kMargin = 30;
    const double x0 = region_x * region_size + kMargin, z0 = region_z * region_size + kMargin;
    const double x1 = x0 + region_size - 2 * kMargin, z1 = z0 + region_size - 2 * kMargin;
    // Tracks stay on dry land inside the region and on the village's side of the freeway, clear of its ramps.
    const auto open = [&](double ax, double az, double bx, double bz) {
        const int steps = static_cast<int>(std::hypot(bx - ax, bz - az) / 8) + 1;
        for (int i = 0; i <= steps; ++i) {
            const double x = lerp(ax, bx, static_cast<double>(i) / steps), z = lerp(az, bz, static_cast<double>(i) / steps);
            if (x < x0 || x > x1 || z < z0 || z > z1 || ground(x, z) < sea_level + 2) {
                return false;
            }
            constexpr double kClear = 62;
            if (freeway && std::abs((freeway->east ? z - region_z * region_size : x - region_x * region_size) - kHalfCity) < kClear + 40 &&
                std::ranges::any_of(freeway->road->points, [&](const RoadPoint& q) { return std::hypot(q.x - x, q.z - z) < kClear; })) {
                return false;
            }
        }
        return true;
    };
    // What stands at the end needs room, and a track beside a paved road is no use to anyone.
    const std::array paved{country_road(region_x, region_z, true), country_road(region_x, region_z, false), country_road(region_x - 1, region_z, true),
                           country_road(region_x, region_z - 1, false)};
    const auto from_paved = [&](double x, double z) {
        double least = 1e9;
        for (const RoadPtr& road : paved) {
            if (road) {
                const RoadPoint& p = road->points[nearest_point(*road, x, z)];
                least = std::min(least, std::hypot(p.x - x, p.z - z));
            }
        }
        return least;
    };
    const auto apart = [&](double x, double z, double room) {
        return from_paved(x, z) > room && from_paved((x + place->x) / 2, (z + place->z) / 2) > 16;
    };
    Rng rng(hash_at(stream_seed(seed_, "tracks"), region_x, 0, region_z));
    // Whether there is room for a sight at the end of a track: ground level enough, dry, and clear of all other roads.
    const auto has_room = [&](const Sight& sight) {
        const SightGround g = ground_of(sight.kind);
        const bool along_x = std::abs(sight.from_x) > std::abs(sight.from_z);
        const double ox = along_x ? std::copysign(1.0, -sight.from_x) : 0, oz = along_x ? 0 : std::copysign(1.0, -sight.from_z);
        constexpr int kStep = 3;
        for (int v = g.v0; v < g.v1 + kStep; v += kStep) {
            for (int u = g.u0; u < g.u1 + kStep; u += kStep) {
                const double ahead = g.ahead + std::min(u, g.u1), right = std::min(v, g.v1);
                const double x = sight.x + ox * ahead - oz * right, z = sight.z + oz * ahead + ox * right, land = ground(x, z);
                // Digging for the roads may still move the ground a little, so ask for less than the builder allows.
                if (by_river(x, z, 4) || std::abs(land - std::floor(sight.height)) > g.slope - 1 || land < sea_level + 2 || x < x0 - 20 || x > x1 + 20 || z < z0 - 20 || z > z1 + 20) {
                    return false;
                }
                for (const RoadPtr& road : found) {
                    const RoadPoint& p = road->points[nearest_point(*road, x, z)];
                    if (std::hypot(p.x - x, p.z - z) < half_width_of(road->kind) + 3) {
                        return false;
                    }
                }
            }
        }
        const double middle_x = sight.x + ox * (g.ahead + (g.u0 + g.u1) / 2.0), middle_z = sight.z + oz * (g.ahead + (g.u0 + g.u1) / 2.0);
        return from_paved(middle_x, middle_z) > 26 &&
               std::ranges::none_of(sights, [&](const Sight& other) { return std::hypot(other.x - middle_x, other.z - middle_z) < 40; });
    };
    // Lays a track with something at its end, unless that would not fit there.
    const auto add = [&](RoadKind kind, const Knot& from, double from_height, double x, double z, double bend, SightKind kind_of_sight) {
        const double end = ground(x, z);
        const std::uint64_t noise = rng.bits();
        const double length = std::hypot(from.x - x, from.z - z);
        if (!has_room({kind_of_sight, x, z, end, (from.x - x) / length, (from.z - z) / length})) {
            return false;
        }
        const RoadPtr road = lay(kind, {from, {x, z}}, {from_height, end, kind == RoadKind::path ? kHikeGrade : kTrackGrade, {}, {}}, noise, bend);
        const RoadPoint& back = road->points[road->points.size() - 2];
        const Sight sight{kind_of_sight, x, z, end, back.x - x, back.z - z};
        if (!has_room(sight)) {
            return false;
        }
        found.push_back(road);
        sights.push_back(sight);
        return true;
    };

    // The hike: up to the highest place that can be reached.
    constexpr double kSteepHike = 0.42, kSteepTrack = 0.26;  // on average
    struct Summit {
        double score, x, z;
    };
    std::vector<Summit> summits;
    for (int i = 0; i < 72; ++i) {
        const double angle = i * 2 * std::numbers::pi / 24 + rng.range(-0.1, 0.1), length = rng.range(100, 280);
        const double x = place->x + std::cos(angle) * length, z = place->z + std::sin(angle) * length;
        if (open(place->x, place->z, x, z) && std::abs(ground(x, z) - place->ground) < kSteepHike * length && apart(x, z, 24)) {
            summits.push_back({ground(x, z) - length * 0.03, x, z});
        }
    }
    std::ranges::stable_sort(summits, std::ranges::greater{}, &Summit::score);
    if (std::ranges::any_of(summits, [&](const Summit& top) {
            return add(RoadKind::path, {place->x, place->z}, place->ground, top.x, top.z, 20, SightKind::viewpoint);
        })) {
        // Side paths from the hike to a camp and a ruin.
        const RoadPtr hike = found.front();
        for (const bool camp : {true, false}) {
            for (int attempt = 0; attempt < 12; ++attempt) {
                const RoadPoint p = hike->points[static_cast<std::size_t>(static_cast<double>(hike->points.size()) * rng.range(0.35, 0.85))];
                const double side = camp == (attempt % 2 == 0) ? 1 : -1, length = rng.range(42, 70);
                const double x = p.x - p.along_z * side * length, z = p.z + p.along_x * side * length;
                if (open(p.x, p.z, x, z) && std::abs(ground(x, z) - p.height) < kSteepHike * length && from_paved(x, z) > 36 && std::hypot(x - place->x, z - place->z) > 90 &&
                    add(RoadKind::path, {p.x, p.z}, p.height, x, z, 6, camp ? SightKind::campsite : SightKind::ruin)) {
                    break;
                }
            }
        }
    }
    constexpr int kFarmTracks = 3;
    bool mill = false;
    for (int i = 0; i < kFarmTracks; ++i) {
        for (int attempt = 0; attempt < 20; ++attempt) {
            const double angle = (i + rng.range(0.1, 0.9)) * 2 * std::numbers::pi / kFarmTracks, length = rng.range(85, 170);
            const double x = place->x + std::cos(angle) * length, z = place->z + std::sin(angle) * length;
            if (open(place->x, place->z, x, z) && std::abs(ground(x, z) - place->ground) < kSteepTrack * length && apart(x, z, 40)) {
                if (add(RoadKind::dirt, {place->x, place->z}, place->ground, x, z, 20, mill ? SightKind::farmstead : SightKind::windmill)) {
                    mill = true;
                    break;
                }
            }
        }
    }
    return found;
}

std::vector<Sight> Atlas::sights(int region_x, int region_z) const {
    tracks(region_x, region_z);
    return sights_[{region_x, region_z}];
}

std::vector<Footprint> Atlas::built_up(int region_x, int region_z) const {
    std::vector<Footprint> found;
    // From one corner to the other, in blocks ahead and to the right of a place.
    const auto add = [&](double x, double z, double ahead_x, double ahead_z, double u0, double v0, double u1, double v1) {
        const double ax = x + ahead_x * u0 - ahead_z * v0, az = z + ahead_z * u0 + ahead_x * v0;
        const double bx = x + ahead_x * u1 - ahead_z * v1, bz = z + ahead_z * u1 + ahead_x * v1;
        found.push_back({std::floor(std::min(ax, bx)), std::floor(std::min(az, bz)), std::ceil(std::max(ax, bx)), std::ceil(std::max(az, bz))});
    };
    // Everything here lies along the axes, whichever way its road happens to run.
    const auto axis = [](double x, double z) {
        return std::abs(x) > std::abs(z) ? std::pair{std::copysign(1.0, x), 0.0} : std::pair{0.0, std::copysign(1.0, z)};
    };
    if (const auto area = service_area(region_x, region_z)) {
        const RoadPoint& p = area->freeway.road->points[area->freeway.point];
        const auto [ax, az] = axis(p.along_x, p.along_z);
        for (const int side : {0, 1}) {
            if (area->lanes[static_cast<std::size_t>(side)]) {
                const double way = side == 0 ? 1 : -1;
                add(p.x, p.z, ax * way, az * way, -kServiceHalf, 0, kServiceHalf, kServiceFar);
            }
        }
    }
    if (const RoadPtr rail = railway(region_x, region_z)) {
        const RoadPoint &a = rail->points.front(), &b = rail->points.back();
        for (const auto& [end, way] : {std::pair{&a, 1.0}, {&b, -1.0}}) {
            const auto [ax, az] = axis(end->along_x, end->along_z);
            add(end->x, end->z, ax * way, az * way, -kStationForecourt, -kStationHalf, kPlatformEnd - kStationForecourt + 1, kStationHalf);
        }
    }
    if (region_z == 0 && std::abs(region_x) == 1) {
        const bool east = region_x == 1;
        add(east ? region_size : 0, capital_gate(east).z, region_x, 0, 0, -kCapitalHalf, kCapitalParking, kCapitalHalf);
    }
    for (const Sight& sight : sights(region_x, region_z)) {
        const auto [ax, az] = axis(-sight.from_x, -sight.from_z);
        const SightGround g = ground_of(sight.kind);
        add(sight.x, sight.z, ax, az, g.ahead + g.u0, g.v0, g.ahead + g.u1, g.v1);
    }
    return found;
}

// From the freeway's end to the capital: paved to the gateway, then on foot over cobbles.
Atlas::RoadPtr Atlas::capital_road(bool east) const {
    const auto [entry, is_new] = made_.try_emplace({{east ? 1 : -1, 0}, kGateRoad});
    if (is_new) {
        const CapitalGate gate = capital_gate(east);
        const double end = east ? region_size + kCapitalParking : -kCapitalParking;
        entry->second = lay(RoadKind::paved, {{end, gate.z}, {gate.x, gate.z}}, {gate.height, gate.height, kPavedGrade, [=](double, double) { return std::optional(gate.height); }, {}}, 0, 0);
    }
    return entry->second;
}

std::vector<Atlas::RoadPtr> Atlas::roads(int region_x, int region_z) const {
    std::vector<RoadPtr> all = freeways_near(region_x, region_z);
    const auto add = [&](const RoadPtr& road) {
        if (road) {
            all.push_back(road);
        }
    };
    for (int x = region_x - 1; x <= region_x + 1; ++x) {
        for (int z = region_z - 1; z <= region_z + 1; ++z) {
            for (const bool east : {true, false}) {
                add(country_road(x, z, east));
            }
            add(railway(x, z));
            std::ranges::for_each(ramps(x, z), add);
            std::ranges::for_each(tracks(x, z), add);
        }
    }
    if (region_z == 0 && std::abs(region_x) <= 1) {
        for (const bool east : {true, false}) {
            add(capital_road(east));
        }
    }
    const double x0 = region_x * region_size, z0 = region_z * region_size;
    std::erase_if(all, [&](const RoadPtr& road) {
        return road->x1 < x0 || road->x0 > x0 + region_size || road->z1 < z0 || road->z0 > z0 + region_size;
    });
    std::ranges::stable_sort(all, {}, [](const RoadPtr& road) { return rank_of(road->kind); });
    return all;
}
