#include "country/atlas.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>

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
constexpr double kOpenCrossroads = 36;   // two roads that meet on the level do so under the sky, at least this far out
constexpr double kDeepCutting = 60;
constexpr double kUnderpass = 7;         // from the road below up to the freeway's surface
constexpr double kOverpass = 9;          // and from the freeway up to a road above it
constexpr double kOverWater = sea_level + 7;
constexpr double kLevelCrossing = 36;    // the paved road is level this far either side of a junction, past the ramps
constexpr double kRampLane = 31;         // ramps meet the paved road this far from the freeway's middle
constexpr double kMerged = 17;           // nearer than this, a ramp is still part of the freeway
constexpr double kHarbourMouth = 600;    // where the freeway crosses it, counted from the capital's corner
constexpr double kShipsBelow = 26;       // the bridge there is this high above the water, if the land around allows
constexpr double kStreetMiddle = 0.5;    // city streets are an odd number of blocks wide

// Slots in the table of remembered roads.
enum Made { kFreewayEast, kFreewaySouth, kPavedEast, kPavedSouth, kRailway, kGateRoad, kSideLow, kSideHigh, kApproach, kCorner };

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

// The point of a road that is as far along the region as `q`, counted in z if `by_z`.
std::size_t level_with(const Highway& road, const RoadPoint& q, bool by_z) {
    const auto away = [&](const RoadPoint& p) { return std::abs(by_z ? p.z - q.z : p.x - q.x); };
    return static_cast<std::size_t>(std::ranges::min_element(road.points, {}, away) - road.points.begin());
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

bool beside_capital(int region_x, int region_z) { return region_z == 0 && std::abs(region_x) == 1; }

double region_middle(int region) { return region * region_size + region_size / 2.0; }

}  // namespace

Atlas::Atlas(std::uint64_t seed) : world_seed_(seed), seed_(stream_seed(seed, "atlas")), land_(seed) {}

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
    if (average < 48 && !(region_z == 0 && std::abs(region_x) == kCityEvery)) {
        return std::nullopt;  // open sea; but the freeway past the capital needs a city at both ends
    }
    site.ground = static_cast<int>(std::clamp(average, kLowestStreet, 110.0));
    constexpr int kModern = 4;
    site.character = static_cast<Character>(1 + hash_at(seed_, region_x, 1, region_z) % kModern);
    return site;
}

double Atlas::ground(double x, double z) const {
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
    return shape_relief(seed_, x, z, height, warmth(x, z), freedom);
}

double Atlas::warmth(double x, double z) const {
    // The capital's own weather is mild.
    const double away = smoothstep(500, 1100, std::hypot(x - kHalfCity, z - kHalfCity));
    return 0.5 + (fbm2(seed_ ^ 0x71, x / 1300, z / 1300, 3) - 0.5) * away;
}

Climate Atlas::climate(double x, double z) const {
    const double here = warmth(x, z) + 0.02 * (noise2(seed_ ^ 0x72, x / 9, z / 9) - 0.5);
    return here > kDryFrom ? Climate::dry : here < kColdFrom ? Climate::cold : Climate::mild;
}

std::optional<Village> Atlas::possible_village(int region_x, int region_z) const {
    const auto [entry, is_new] = villages_.try_emplace({region_x, region_z});
    if (is_new) {
        entry->second = find_village(region_x, region_z);
    }
    return entry->second;
}

int Atlas::ways_on(int region_x, int region_z, std::pair<int, int> from, int depth) const {
    int ways = 0;
    const auto count = [&](int x, int z, const RoadPtr& road) {
        if (ways < 2 && road && std::pair{x, z} != from && (depth == 0 || city(x, z) || through(x, z) || ways_on(x, z, {region_x, region_z}, depth - 1) > 0)) {
            ++ways;
        }
    };
    for (const auto& [dx, dz] : {std::pair{1, 0}, {0, 1}, {-1, 0}, {0, -1}}) {
        if (ways < 2) {
            count(region_x + dx, region_z + dz, possible_road(std::min(region_x, region_x + dx), std::min(region_z, region_z + dz), dx != 0));
        }
    }
    for (const auto& [dx, dz] : {std::pair{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}) {
        if (ways < 2) {
            count(region_x + dx, region_z + dz, corner_road(region_x, region_z, dx, dz));
        }
    }
    return ways;
}

std::optional<Village> Atlas::village(int region_x, int region_z) const {
    const auto place = possible_village(region_x, region_z);
    if (!place) {
        return std::nullopt;
    }
    const auto kept = kept_.find({region_x, region_z});
    if (kept != kept_.end()) {
        return kept->second ? place : std::nullopt;
    }
    // Far along a coast this looks no further than a few villages.
    constexpr int kLookAhead = 5;
    const bool keep = through(region_x, region_z) || ways_on(region_x, region_z, {region_x, region_z}, kLookAhead) >= 2;
    kept_[{region_x, region_z}] = keep;
    return keep ? place : std::nullopt;
}

std::optional<Village> Atlas::find_village(int region_x, int region_z) const {
    if (city(region_x, region_z)) {
        return std::nullopt;
    }
    Rng rng(hash_at(stream_seed(seed_, "villages"), region_x, 0, region_z));
    // A freeway crosses the middle of the region one way or the other, so villages keep to its sides.
    const int only = only_side(region_x, region_z);
    const bool freeway_east = region_x % kCityEvery != 0;
    for (int attempt = 0; attempt < 24; ++attempt) {
        const double x = region_x * region_size + (rng.chance(0.5) ? rng.range(90, 160) : rng.range(352, 422));
        // Beside the capital the freeway swings south, so there they keep to the north.
        const double z = region_z * region_size + (rng.chance(0.5) || beside_capital(region_x, region_z) ? rng.range(90, 160) : rng.range(352, 422));
        const double across = (freeway_east ? z - region_z * region_size : x - region_x * region_size) - kHalfCity;
        if (across * only < 0) {
            continue;  // its road would have to cross the freeway at the city's edge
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
        p.carried = over > kBridgeAbove || land < sea_level + 1 ? Carried::bridge : over < -kTunnelBelow ? Carried::tunnel : Carried::ground;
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
        if (end > i && end - i < kShortestTunnel) {
            for (std::size_t k = i; k < end; ++k) {
                road.points[k].carried = Carried::ground;
            }
        }
        i = std::max(i, end);
    }
}

void Atlas::open_up(Highway& road, double x, double z, double reach, double deepest) const {
    for (RoadPoint& p : road.points) {
        if (p.carried == Carried::tunnel && std::hypot(p.x - x, p.z - z) < reach && ground(p.x, p.z) - p.height < deepest) {
            p.carried = Carried::ground;
        }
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
    std::vector<double> highest(n, kNone), lowest(n, -kNone);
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
        if (const auto pin = profile.pins ? profile.pins(p.x, p.z) : std::nullopt) {
            highest[i] = lowest[i] = *pin;
        }
    }
    // Roads are level where they meet others.
    const auto level = [&](double wanted) { return kind == RoadKind::path || kind == RoadKind::rail ? 1 : std::clamp<std::size_t>(static_cast<std::size_t>(wanted), 1, std::max<std::size_t>(1, n / 3)); };
    for (std::size_t i = 0; i < level(profile.level_from); ++i) {
        highest[i] = lowest[i] = profile.from;
    }
    for (std::size_t i = 0; i < level(profile.level_to); ++i) {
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
    const auto near = possible_village(region_x, region_z);
    const double wanted = near ? (east ? near->x - region_x * region_size : near->z - region_z * region_size) : hash_at(seed_, region_x, 8, region_z) % 2 == 0 ? 0 : region_size;
    const double crossing = std::clamp(wanted, kRoomForRamps, region_size - kRoomForRamps);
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
    if (old(*from) || old(*to)) {
        return nullptr;  // the capital has a mountain behind it and the sea in front; for the way past it see bypass()
    }
    // Along the freeway from the corner of the region it crosses, and across it.
    const double corner_x = (region_x + (east ? 1 : 0)) * region_size, corner_z = (region_z + (east ? 0 : 1)) * region_size;
    const auto place = [&](double along, double across) {
        return east ? Knot{corner_x + along, corner_z + across, 1, 0} : Knot{corner_x + across, corner_z + along, 0, 1};
    };
    const double start = 0, end = region_size;
    const double start_across = lines_of(*from, east ? Dir::east : Dir::south).freeway + kStreetMiddle, end_across = lines_of(*to, east ? Dir::west : Dir::north).freeway + kStreetMiddle;
    const double from_height = from->ground, to_height = to->ground;
    Rng rng(hash_at(seed_, region_x, east ? 2 : 3, region_z));
    const auto [crossing, rest] = stops(region_x + (east ? 1 : 0), region_z + (east ? 0 : 1), east);
    const bool early = crossing < rest;
    const double straight = kServiceHalf + 6;  // through the rest area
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
    const auto place = possible_village(region_x, region_z);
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
    const auto place = possible_village(region_x, region_z);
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

Atlas::RoadPtr Atlas::bypass() const {
    const auto [entry, is_new] = made_.try_emplace({{0, 0}, kApproach});
    const auto west = city(-kCityEvery, 0), east = city(kCityEvery, 0);
    if (!is_new || !west || !east) {
        return entry->second;
    }
    const double start = -region_size, end = 2 * region_size;
    const double from_z = lines_of(*west, Dir::east).freeway + kStreetMiddle, to_z = lines_of(*east, Dir::west).freeway + kStreetMiddle;
    // Each side is one double bend. In its middle, where the road is straight for a while, the way to the capital crosses.
    const std::array middles{Knot{start / 2, (from_z + kHarbourMouth) / 2}, Knot{(end + region_size) / 2, (to_z + kHarbourMouth) / 2}};
    constexpr double kClimb = kFreewayGrade * 0.9, kSpan = 330, kLevelHere = 6, kHalfBridge = 300;
    std::array<double, 2> heights{};
    double bridge = sea_level + kShipsBelow;
    for (std::size_t i = 0; i < heights.size(); ++i) {
        const Knot& middle = middles[i];
        const double gate = capital_gate(i == 1).height - kOverpass, near = (i == 0 ? west : east)->ground;
        const double wanted = std::clamp(std::max(ground(middle.x, middle.z), sea_level + 4.0), gate - 14, gate + 6);
        heights[i] = std::round(std::clamp(wanted, near - kSpan * kClimb, near + kSpan * kClimb));
        bridge = std::min(bridge, heights[i] + (kSpan + region_size / 2.0 - kHalfBridge) * kClimb);
    }
    const auto pins = [=](double x, double z) -> std::optional<double> {
        for (std::size_t i = 0; i < heights.size(); ++i) {
            if (std::hypot(x - middles[i].x, z - middles[i].z) < kLevelHere) {
                return heights[i];
            }
        }
        return std::abs(x - region_size / 2.0) < kHalfBridge ? std::optional(bridge) : std::nullopt;
    };
    auto road = std::make_shared<Highway>(*lay(RoadKind::freeway, {{start, from_z, 1, 0}, {0, kHarbourMouth, 1, 0}, {region_size, kHarbourMouth, 1, 0}, {end, to_z, 1, 0}},
                        {static_cast<double>(west->ground), static_cast<double>(east->ground), kFreewayGrade, pins, {}, {middles[0], middles[1]}, 130}, 0, 0));
    // The interchanges lie in the open, in a cutting if need be.
    constexpr double kInterchange = 170, kDeepestCutting = 28;
    for (const Knot& middle : middles) {
        open_up(*road, middle.x, middle.z, kInterchange, kDeepestCutting);
    }
    entry->second = road;
    return entry->second;
}

Atlas::RoadPtr Atlas::capital_approach(bool east) const {
    const RoadPtr freeway = bypass();
    const auto [entry, is_new] = made_.try_emplace({{east ? 1 : -1, 0}, kApproach});
    if (!is_new || !freeway) {
        return entry->second;
    }
    const CitySite site = *city(east ? kCityEvery : -kCityEvery, 0);
    const CapitalGate gate = capital_gate(east);
    const double out = east ? 1 : -1, border = east ? 2 * region_size : -region_size;
    const RoadPoint& q = freeway->points[nearest_point(*freeway, region_middle(east ? 1 : -1), (kHarbourMouth + kHalfCity) / 2)];
    // Straight across, from the capital's side to the far one.
    const double way = q.along_z * out < 0 ? 1 : -1, nx = -q.along_z * way, nz = q.along_x * way;
    constexpr double kStraight = 44;
    const double level = std::floor(q.height) + kOverpass;
    const std::vector<Knot> knots{{(east ? region_size : 0) + out * kCapitalParking, gate.z, out, 0},
                                  {q.x - nx * kStraight, q.z - nz * kStraight, nx, nz},
                                  {q.x + nx * kStraight, q.z + nz * kStraight, nx, nz},
                                  {border, lines_of(site, east ? Dir::west : Dir::east).high + kStreetMiddle, out, 0}};
    const auto pins = [level, x0 = q.x, z0 = q.z](double x, double z) { return std::hypot(x - x0, z - z0) <= kLevelCrossing ? std::optional(level) : std::nullopt; };
    auto road = std::make_shared<Highway>(*lay(RoadKind::paved, knots, {gate.height, static_cast<double>(site.ground), kPavedGrade, pins, {}}, 0, 0));
    for (RoadPoint& p : road->points) {
        if (std::hypot(p.x - q.x, p.z - q.z) < half_width_of(RoadKind::freeway) + 2 + kOverpass / 0.62) {
            p.carried = Carried::bridge;
        }
    }
    entry->second = road;
    return entry->second;
}

std::optional<Interchange> Atlas::capital_junction(int region_x, int region_z) const {
    const RoadPtr freeway = beside_capital(region_x, region_z) ? bypass() : nullptr;
    const RoadPtr paved = freeway ? capital_approach(region_x > 0) : nullptr;
    if (!paved) {
        return std::nullopt;
    }
    const std::size_t on = nearest_point(*freeway, region_middle(region_x), (kHarbourMouth + kHalfCity) / 2);
    return Interchange{{freeway, on}, {paved, nearest_point(*paved, freeway->points[on].x, freeway->points[on].z)}, true};
}

std::vector<Atlas::RoadPtr> Atlas::freeways_near(int region_x, int region_z) const {
    std::vector<RoadPtr> found;
    constexpr int kNearCapital = 3;
    if (std::max(std::abs(region_x), std::abs(region_z)) <= kNearCapital) {
        if (RoadPtr past = bypass()) {
            found.push_back(std::move(past));
        }
    }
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
        // Country roads enter a city along one of its outermost streets, on the side they come from.
        const double dx = towards.x - site->x, dz = towards.z - site->z;
        const double corner_x = region_x * region_size, corner_z = region_z * region_size;
        if (std::abs(dx) > std::abs(dz)) {
            const CityLines lines = lines_of(*site, dx > 0 ? Dir::east : Dir::west);
            return Node{site->x + (dx > 0 ? kHalfCity : -kHalfCity), corner_z + (dz > 0 ? lines.high : lines.low) + kStreetMiddle, static_cast<double>(site->ground), dx > 0 ? 1.0 : -1.0, 0};
        }
        const CityLines lines = lines_of(*site, dz > 0 ? Dir::south : Dir::north);
        return Node{corner_x + (dx > 0 ? lines.high : lines.low) + kStreetMiddle, site->z + (dz > 0 ? kHalfCity : -kHalfCity), static_cast<double>(site->ground), 0, dz > 0 ? 1.0 : -1.0};
    }
    const auto place = possible_village(region_x, region_z);
    return place ? std::optional(Node{place->x, place->z, place->ground}) : std::nullopt;
}

Atlas::RoadPtr Atlas::possible_road(int region_x, int region_z, bool east) const {
    const auto [entry, is_new] = made_.try_emplace({{region_x, region_z}, east ? kPavedEast : kPavedSouth});
    if (!is_new) {
        return entry->second;
    }
    const int other_x = region_x + (east ? 1 : 0), other_z = region_z + (east ? 0 : 1);
    const auto middle = [&](int x, int z) {
        const auto place = possible_village(x, z);
        return place ? Node{place->x, place->z, 0} : Node{region_middle(x), region_middle(z), 0};
    };
    const auto a = country_node(region_x, region_z, middle(other_x, other_z));
    const auto b = country_node(other_x, other_z, middle(region_x, region_z));
    if (!a || !b) {
        return nullptr;
    }
    if (!east && beside_capital(region_x, region_z)) {
        return nullptr;  // the freeway and the road to the capital fill the land to the south
    }
    // Roads meet at right angles in a village, whichever way they come from. The whole crossing is turned a little.
    const auto heading = [&](int x, int z) {
        const double turned = (unit_at(seed_, x, 21, z) - 0.5) * 0.5, c = std::cos(turned), s = std::sin(turned);
        return east ? std::pair{c, s} : std::pair{-s, c};
    };
    const bool from_village = a->away_x == 0 && a->away_z == 0, to_village = b->away_x == 0 && b->away_z == 0;
    const auto [ahx, ahz] = heading(region_x, region_z);
    const auto [bhx, bhz] = heading(other_x, other_z);
    std::vector<Knot> knots{from_village ? Knot{a->x, a->z, ahx, ahz} : Knot{a->x, a->z, a->away_x, a->away_z},
                            to_village ? Knot{b->x, b->z, bhx, bhz} : Knot{b->x, b->z, -b->away_x, -b->away_z}};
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
        // Then the road from city to city, which it crosses on the level.
        const RoadPtr along = side_road(home_x, home_z, -past->village_side);
        double along_height = 0, along_across = 0;
        if (along) {
            const RoadPoint& r = along->points[level_with(*along, q, east)];
            along_height = r.height;
            along_across = east ? r.x : r.z;
            (past->village_side < 0 ? after : before) = std::abs(along_across - (east ? q.x : q.z)) + 16;
        }
        knots.insert(knots.begin() + 1, {Knot{q.x - dx * before, q.z - dz * before, dx, dz}, Knot{q.x + dx * after, q.z + dz * after, dx, dz}});
        std::erase(profile.pass_under, past->road);
        const double level = how->height;
        profile.pins = [=](double x, double z) -> std::optional<double> {
            if (std::hypot(x - q.x, z - q.z) <= kLevelCrossing) {
                return level;
            }
            constexpr double kAcrossRails = half_width_of(RoadKind::rail) + 2;
            constexpr double kAcrossRoad = half_width_of(RoadKind::paved) + 3;
            if (std::abs(east ? z - q.z : x - q.x) >= 20) {
                return std::nullopt;
            }
            const double across = east ? x : z;
            if (rails && std::abs(across - rail_across) <= kAcrossRails) {
                return rail_height;
            }
            return along && std::abs(across - along_across) <= kAcrossRoad ? std::optional(along_height) : std::nullopt;
        };
    }
    const double length = std::hypot(a->x - b->x, a->z - b->z);
    const auto shared = [](const Knot& end, const Knot& next) { return std::clamp(std::hypot(next.x - end.x, next.z - end.z) / 5, 5.0, 16.0); };
    profile.level_from = from_village ? shared(knots[0], knots[1]) : 5;
    profile.level_to = to_village ? shared(knots.back(), knots[knots.size() - 2]) : 5;
    const auto draw = [&] { return lay(RoadKind::paved, knots, profile, hash_at(seed_, region_x, east ? 4 : 5, region_z), std::min(past ? 14.0 : 40.0, length / 7)); };
    RoadPtr road = draw();
    if (sharpest_bend(road->points) < kTightestPaved && (from_village || to_village)) {
        // There is no room to swing round; then it comes straight from where it was.
        for (auto& [knot, free] : {std::pair{&knots.front(), from_village}, std::pair{&knots.back(), to_village}}) {
            if (free) {
                knot->along_x = knot->along_z = 0;
            }
        }
        road = draw();
    }
    if (steepest(*road) > kSteepestPaved * 1.05 || sharpest_bend(road->points) < kTightestPaved) {
        return nullptr;
    }
    if (past) {
        const RoadPoint& q = past->road->points[past->crossing];
        auto open = std::make_shared<Highway>(*road);
        open_up(*open, q.x, q.z, kLevelCrossing + 10, kDeepCutting);  // where the ramps meet it
        if (const RoadPtr along = side_road(home_x, home_z, -past->village_side)) {
            const RoadPoint& r = along->points[level_with(*along, q, east)];
            open_up(*open, r.x, r.z, kOpenCrossroads, kDeepCutting);
            if (open->points[nearest_point(*open, r.x, r.z)].carried == Carried::tunnel) {
                return nullptr;  // nobody builds a crossroads deep inside a mountain
            }
        }
        road = open;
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

Atlas::RoadPtr Atlas::country_road(int region_x, int region_z, bool east) const {
    const auto stands = [&](int x, int z) { return city(x, z) || village(x, z); };
    return stands(region_x, region_z) && stands(region_x + (east ? 1 : 0), region_z + (east ? 0 : 1)) ? possible_road(region_x, region_z, east) : nullptr;
}

// Between two modern cities, beside the freeway and on the far side from the village. It ends in a station at each
// city's edge, where the second street comes out.
Atlas::RoadPtr Atlas::corner_road(int region_x, int region_z, int dx, int dz) const {
    const auto [entry, is_new] = made_.try_emplace({{region_x, region_z}, kCorner + (dx > 0 ? 1 : 0) + (dz > 0 ? 2 : 0)});
    if (!is_new) {
        return entry->second;
    }
    const auto site = city(region_x + dx, region_z + dz);
    const auto place = possible_village(region_x, region_z);
    if (!site || !place || site->character == Character::old_town) {
        return nullptr;
    }
    // Whether the outermost street nearest this region already leads out on one of the two sides.
    const auto leads_out = [&](int x, int z, bool north_south) {
        if (through(x, z)) {
            return true;
        }
        const auto near = possible_village(x, z);
        if (!near || ((north_south ? near->x - site->x : near->z - site->z) > 0) != ((north_south ? dx : dz) < 0)) {
            return false;
        }
        return possible_road(north_south ? x : std::min(x, site->region_x), north_south ? std::min(z, site->region_z) : z, !north_south) != nullptr;
    };
    if (leads_out(region_x + dx, region_z, true) || leads_out(region_x, region_z + dz, false)) {
        return nullptr;
    }
    const CityLines lines = lines_of(*site, dz > 0 ? Dir::north : Dir::south);
    const double x = site->region_x * region_size + (dx > 0 ? lines.low : lines.high) + kStreetMiddle, z = site->z - dz * kHalfCity;
    const RoadPtr road = lay(RoadKind::paved, {{x, z, 0, static_cast<double>(-dz)}, {place->x, place->z}}, {static_cast<double>(site->ground), place->ground, kPavedGrade, {}, {}, {}, 0, 5, 16},
                             hash_at(seed_, region_x, 14 + dx + 3 * dz, region_z), 24);
    if (steepest(*road) <= kSteepestPaved && sharpest_bend(road->points) >= kTightestPaved) {
        entry->second = road;
    }
    return entry->second;
}

CityLines Atlas::lines_of(const CitySite&, Dir) { return {}; }

int Atlas::only_side(int region_x, int region_z) const {
    for (const auto& [side, dx, dz] : {std::tuple{Dir::west, 1, 0}, {Dir::east, -1, 0}, {Dir::north, 0, 1}, {Dir::south, 0, -1}}) {
        if (const auto site = city(region_x + dx, region_z + dz); site && site->character != Character::old_town) {
            if (const CityLines lines = lines_of(*site, side); lines.low == lines.high) {
                return lines.low < lines.freeway ? -1 : 1;
            }
        }
    }
    return 0;
}

std::vector<CityExit> Atlas::exits(int region_x, int region_z) const {
    std::vector<CityExit> found;
    const auto site = city(region_x, region_z);
    if (!site || site->character == Character::old_town) {
        return found;
    }
    const double corner_x = region_x * region_size, corner_z = region_z * region_size;
    for (const auto& [side, dx, dz] : {std::tuple{Dir::north, 0, -1}, {Dir::east, 1, 0}, {Dir::south, 0, 1}, {Dir::west, -1, 0}}) {
        const double edge = dx != 0 ? site->x + dx * kHalfCity : site->z + dz * kHalfCity;
        for (const RoadPtr& road : roads(region_x + dx, region_z + dz)) {
            const bool station = road->kind == RoadKind::rail;
            if (!station && road->kind != RoadKind::freeway && road->kind != RoadKind::paved) {
                continue;
            }
            for (const RoadPoint* end : {&road->points.front(), &road->points.back()}) {
                const double beyond = std::abs((dx != 0 ? end->x : end->z) - edge), along = dx != 0 ? end->z - corner_z : end->x - corner_x;
                if (beyond < (station ? kStationForecourt : 0) + 1.5 && along > 0 && along < region_size) {
                    found.push_back({side, static_cast<int>(std::floor(along)), road->kind, static_cast<int>(std::floor(end->height))});
                }
            }
        }
    }
    std::ranges::sort(found, {}, [](const CityExit& exit) { return std::pair{exit.side, exit.line}; });
    return found;
}

Atlas::RoadPtr Atlas::side_road(int region_x, int region_z, int side) const {
    const auto [entry, is_new] = made_.try_emplace({{region_x, region_z}, side < 0 ? kSideLow : kSideHigh});
    if (!is_new) {
        return entry->second;
    }
    const auto beside = through(region_x, region_z);
    const int only = only_side(region_x, region_z);
    if (!beside || beside->village_side == side || (only != 0 && (only != side || beside->village_side != 0))) {
        return nullptr;
    }
    const auto from = beside->east ? city(region_x - 1, region_z) : city(region_x, region_z - 1);
    const auto to = beside->east ? city(region_x + 1, region_z) : city(region_x, region_z + 1);
    if (from->character == Character::old_town || to->character == Character::old_town) {
        return nullptr;
    }
    const double corner_x = region_x * region_size, corner_z = region_z * region_size;
    const auto line = [&](const CitySite& site, Dir towards) {
        const CityLines lines = lines_of(site, towards);
        return (side < 0 ? lines.low : lines.high) + kStreetMiddle;
    };
    const auto place = [&](double along, double across) {
        return beside->east ? Knot{corner_x + along, corner_z + across, 1, 0} : Knot{corner_x + across, corner_z + along, 0, 1};
    };
    const double start_across = line(*from, beside->east ? Dir::east : Dir::south), end_across = line(*to, beside->east ? Dir::west : Dir::north);
    std::vector<Knot> knots{place(0, start_across), place(region_size, end_across)};
    Profile profile{static_cast<double>(from->ground), static_cast<double>(to->ground), kPavedGrade, {}, {}};
    if (const auto how = crossing(*beside)) {
        // The village's road crosses here, on the level: it runs straight, and at a height that road can reach.
        const RoadPoint& q = beside->road->points[beside->crossing];
        const double along = beside->east ? q.x - corner_x : q.z - corner_z;
        const Knot meets = place(along, lerp(start_across, end_across, along / region_size));
        const double apart = std::hypot(meets.x - q.x, meets.z - q.z) - kLevelCrossing - 10;
        double height = how->height, reach = apart * kPavedGrade * 1.1;
        if (const RoadPtr rails = railway(region_x, region_z)) {
            height = rails->points[nearest_point(*rails, meets.x, meets.z)].height;
            reach = 9;
        }
        const auto within = [&](double h, double middle, double room) { return std::clamp(h, middle - room, middle + room); };
        double wanted = within(std::max(ground(meets.x, meets.z), sea_level + 3.0), height, reach);
        // Both cities must be within reach as well.
        constexpr double kNearlyFull = kPavedGrade * 1.5;
        wanted = within(within(wanted, to->ground, (region_size - along - 10) * kNearlyFull), from->ground, (along - 10) * kNearlyFull);
        const double level = std::round(wanted);
        knots.insert(knots.begin() + 1, meets);
        profile.pins = [=](double x, double z) { return std::hypot(x - meets.x, z - meets.z) < 9 ? std::optional(level) : std::nullopt; };
    }
    auto road = std::make_shared<Highway>(*lay(RoadKind::paved, knots, profile, hash_at(seed_, region_x, 12 + side, region_z), 36));
    if (knots.size() > 2) {
        open_up(*road, knots[1].x, knots[1].z, kOpenCrossroads, kDeepCutting);
    }
    entry->second = road;
    return entry->second;
}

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
    const CityLines lines = lines_of(*from, beside->east ? Dir::east : Dir::south);
    const double across = (side < 0 ? lines.station_low : lines.station_high) + kStreetMiddle;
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
            const double out = kKerbSide * travel * lane(away);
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
        constexpr double kDeepest = 26;  // a ramp may lie in an open cutting, not in a tunnel
        for (RoadPoint& p : road->points) {
            if (ground(p.x, p.z) - p.height > kDeepest) {
                return nullptr;
            }
            p.carried = p.carried == Carried::tunnel ? Carried::ground : p.carried;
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
            const double side = kKerbSide * travel * out;
            const double land = ground(middle.x + middle.along_x * along - middle.along_z * side, middle.z + middle.along_z * along + middle.along_x * side);
            if (land < sea_level + 2 || std::abs(land - level) > 17) {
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
        const double out = kKerbSide * travel * lane(away);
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
    constexpr double kAnyLength = 1000, kBeforeRest = 130;
    // Ramps on all four sides of a crossing, or none. Those forward of it along the freeway may be shorter than those behind.
    const auto connect = [&](const RoadSpot& on, const RoadPtr& paved, double longest_behind, double longest_ahead) {
        const RoadPoint& q = on.road->points[on.point];
        for (std::size_t i = 0; i < 4; ++i) {
            const int travel = i < 2 ? 1 : -1;
            const RoadSpot meets{paved, nearest_point(*paved, q.x - q.along_z * kKerbSide * travel * kRampLane, q.z + q.along_x * kKerbSide * travel * kRampLane)};
            const bool ahead = (travel > 0) == (i % 2 == 1);
            found[i] = ramp(on, meets, travel, i % 2 == 0, ahead ? longest_ahead : longest_behind);
        }
        if (std::ranges::any_of(found.begin(), found.begin() + 4, [](const RoadPtr& road) { return road == nullptr; })) {
            std::fill_n(found.begin(), 4, nullptr);
        }
    };
    if (const auto by_capital = capital_junction(region_x, region_z)) {
        connect(by_capital->freeway, by_capital->paved.road, kAnyLength, kAnyLength);
        return found;
    }
    const auto freeway = through(region_x, region_z);
    if (!freeway) {
        return found;
    }
    if (unit_at(seed_, region_x, 10, region_z) < 0.8) {
        for (const int side : {1, -1}) {
            found[side > 0 ? 4 : 5] = service_lane({freeway->road, freeway->rest}, kKerbSide * side);
        }
    }
    if (const auto how = crossing(*freeway)) {
        const bool forwards = freeway->village_side < 0;
        const RoadPtr paved = freeway->east ? country_road(region_x, region_z - (forwards ? 0 : 1), false) : country_road(region_x - (forwards ? 0 : 1), region_z, true);
        if (paved) {
            // Ramps towards the rest area must end before its own lanes begin.
            const bool rests = found[4] || found[5], rest_ahead = freeway->rest > freeway->crossing;
            connect({freeway->road, freeway->crossing}, paved, rests && !rest_ahead ? kBeforeRest : kAnyLength, rests && rest_ahead ? kBeforeRest : kAnyLength);
        }
    }
    return found;
}

std::optional<Interchange> Atlas::junction(int region_x, int region_z) const {
    if (auto by_capital = capital_junction(region_x, region_z)) {
        const std::vector<RoadPtr> all = ramps(region_x, region_z);
        std::copy_n(all.begin(), 4, by_capital->ramps.begin());
        return by_capital;
    }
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
    const std::vector<RoadPtr> freeways = freeways_near(region_x, region_z);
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
            if (std::ranges::any_of(freeways, [&](const RoadPtr& road) {
                    if (x < road->x0 - kClear || x > road->x1 + kClear || z < road->z0 - kClear || z > road->z1 + kClear) {
                        return false;
                    }
                    const RoadPoint& q = road->points[nearest_point(*road, x, z)];
                    return std::hypot(q.x - x, q.z - z) < kClear;
                })) {
                return false;
            }
        }
        return true;
    };
    // What stands at the end needs room, and a track beside a paved road is no use to anyone.
    const std::vector<RoadPtr> paved{country_road(region_x, region_z, true), country_road(region_x, region_z, false), country_road(region_x - 1, region_z, true),
                                     country_road(region_x, region_z - 1, false), corner_road(region_x, region_z, -1, -1), corner_road(region_x, region_z, 1, -1),
                                     corner_road(region_x, region_z, -1, 1), corner_road(region_x, region_z, 1, 1)};
    std::vector<RoadPtr> roads_at_village;
    for (const RoadPtr& road : paved) {
        if (road) {
            roads_at_village.push_back(road);
        }
    }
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
                if (std::abs(land - std::floor(sight.height)) > g.slope - 1 || land < sea_level + 2 || x < x0 - 20 || x > x1 + 20 || z < z0 - 20 || z > z1 + 20) {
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
    const auto over_tracks = [&](double x, double z) -> std::optional<double> {
        for (const RoadPtr& road : found) {
            const RoadPoint& p = road->points[nearest_point(*road, x, z)];
            if (road->kind == RoadKind::dirt && std::hypot(p.x - x, p.z - z) < half_width_of(road->kind) + 1) {
                return p.height;
            }
        }
        return std::nullopt;
    };
    const auto add = [&](RoadKind kind, const Knot& from, double from_height, double x, double z, double bend, SightKind kind_of_sight) {
        const double end = ground(x, z);
        const std::uint64_t noise = rng.bits();
        const double length = std::hypot(from.x - x, from.z - z);
        if (!has_room({kind_of_sight, x, z, end, (from.x - x) / length, (from.z - z) / length})) {
            return false;
        }
        const RoadPtr road = lay(kind, {from, {x, z}}, {from_height, end, kHikeGrade, over_tracks, {}}, noise, bend);
        if (steepest(*road) > kHikeGrade * 1.05) {
            return false;
        }
        const RoadPoint& back = road->points[road->points.size() - 2];
        const Sight sight{kind_of_sight, x, z, end, back.x - x, back.z - z};
        if (!has_room(sight)) {
            return false;
        }
        found.push_back(road);
        sights.push_back(sight);
        return true;
    };

    constexpr double kSteepHike = 0.42;  // on average
    // Farm tracks run from one paved road to another, or back to the village where there is only one. A farm stands beside each.
    constexpr std::size_t kFarmTracks = 3;
    constexpr double kSteepTrack = 0.24, kTrackTurn = 12;
    for (std::size_t attempt = 0; attempt < 90 && !roads_at_village.empty(); ++attempt) {
        if (std::ranges::count(found, RoadKind::dirt, [](const RoadPtr& road) { return road->kind; }) >= static_cast<std::ptrdiff_t>(std::min(kFarmTracks, std::max<std::size_t>(1, roads_at_village.size())))) {
            break;
        }
        const auto any = [&] { return roads_at_village[static_cast<std::size_t>(rng.pick(0, static_cast<int>(roads_at_village.size()) - 1))]; };
        const RoadPtr first = any(), second = any();
        if (first == second && roads_at_village.size() > 1) {
            continue;
        }
        const auto somewhere = [&](const RoadPtr& road) {
            const RoadPoint& start = road->points.front();
            const bool from_here = std::hypot(start.x - place->x, start.z - place->z) < 2;
            const auto away = static_cast<std::size_t>(rng.range(75, 230));
            const std::size_t last = road->points.size() - 1, i = std::min(away, last);
            return road->points[from_here ? i : last - i];
        };
        const RoadPoint p = somewhere(first), q = first == second ? RoadPoint{place->x, place->z, place->ground, 0, 0, 0, Carried::ground} : somewhere(second);
        const double length = std::hypot(p.x - q.x, p.z - q.z);
        constexpr double kNearlyLevel = 0.07;
        if (p.carried != Carried::ground || q.carried != Carried::ground || std::abs(p.slope) > kNearlyLevel || std::abs(q.slope) > kNearlyLevel || length < 70 || length > 300 ||
            std::abs(p.height - q.height) > kSteepTrack * length ||
            !open(p.x, p.z, q.x, q.z)) {
            continue;
        }
        // It leaves each road at a right angle, on the side where the other one lies.
        const auto leave = [](const RoadPoint& a, const RoadPoint& b) {
            const double side = (b.x - a.x) * -a.along_z + (b.z - a.z) * a.along_x > 0 ? 1 : -1;
            return Knot{a.x, a.z, -a.along_z * side, a.along_x * side};
        };
        const Knot from = leave(p, q);
        Knot to = first == second ? Knot{q.x, q.z} : leave(q, p);
        to.along_x = -to.along_x;
        to.along_z = -to.along_z;
        const std::uint64_t noise = rng.bits();
        const RoadPtr road = lay(RoadKind::dirt, {from, to}, {p.height, q.height, kTrackGrade * 0.7, {}, {}}, noise, 14);
        const std::size_t n = road->points.size();
        bool good = steepest(*road) < kTrackGrade && sharpest_bend(road->points) >= kTrackTurn;
        for (std::size_t i = 0; i < n && good; i += 3) {
            const RoadPoint& r = road->points[i];
            constexpr std::size_t kNearEnd = 26;
            const bool middle = i > kNearEnd && i + kNearEnd < n;
            good = open(r.x, r.z, r.x, r.z) && r.carried == Carried::ground && (!middle || from_paved(r.x, r.z) > 18) &&
                   (i > n / 2 && first == second ? true : std::hypot(r.x - place->x, r.z - place->z) > 58) && std::ranges::none_of(found, [&](const RoadPtr& other) {
                       const RoadPoint& near = other->points[nearest_point(*other, r.x, r.z)];
                       return std::hypot(near.x - r.x, near.z - r.z) < 24;
                   });
        }
        if (!good) {
            continue;
        }
        found.push_back(road);
        // The farm has a short drive of its own.
        const SightKind farm = std::ranges::contains(sights, SightKind::windmill, &Sight::kind) ? SightKind::farmstead : SightKind::windmill;
        for (int tries = 0; tries < 16; ++tries) {
            const RoadPoint& r = road->points[static_cast<std::size_t>(static_cast<double>(n) * rng.range(0.25, 0.75))];
            const double side = tries % 2 == 0 ? 1 : -1, away = 11;
            const double x = r.x - r.along_z * side * away, z = r.z + r.along_x * side * away;
            if (std::abs(ground(x, z) - r.height) < kSteepHike * away && add(RoadKind::path, {r.x, r.z, -r.along_z * side, r.along_x * side}, r.height, x, z, 0, farm)) {
                break;
            }
        }
    }
    // The hike: up to the highest place that can be reached.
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
        const RoadPtr hike = found.back();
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
            add(side_road(x, z, -1));
            add(side_road(x, z, 1));
            for (const auto& [dx, dz] : village(x, z) ? std::vector<std::pair<int, int>>{{-1, -1}, {1, -1}, {-1, 1}, {1, 1}} : std::vector<std::pair<int, int>>{}) {
                add(corner_road(x, z, dx, dz));
            }
            add(railway(x, z));
            std::ranges::for_each(ramps(x, z), add);
            std::ranges::for_each(tracks(x, z), add);
        }
    }
    if (std::abs(region_z) <= 1 && std::abs(region_x) <= 2) {
        for (const bool east : {true, false}) {
            add(capital_road(east));
            add(capital_approach(east));
        }
    }
    const double x0 = region_x * region_size, z0 = region_z * region_size;
    std::erase_if(all, [&](const RoadPtr& road) {
        return road->x1 < x0 || road->x0 > x0 + region_size || road->z1 < z0 || road->z0 > z0 + region_size;
    });
    std::ranges::stable_sort(all, {}, [](const RoadPtr& road) { return rank_of(road->kind); });
    return all;
}
