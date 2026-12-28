#include "country/resort.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

#include "core/noise.hpp"
#include "country/relief.hpp"

namespace {

constexpr int kStep = 4;                    // the land is looked at every so many blocks
constexpr int kCells = region_size / kStep;
constexpr int kEnds = 32;                   // levelled ground fades out over this far beyond both ends
constexpr int kSand = 24;                   // dry sand at its narrowest
constexpr int kLeastDepth = kPromenadeWidth + 18;  // from the beach to the back of the resort
constexpr int kMostDepth = kPromenadeWidth + 34;
constexpr int kFromBorder = 22;             // room for the lane behind the resort
constexpr int kPier = 56;                   // from the promenade's edge out to the pier's head
constexpr int kPierHead = 24;
constexpr int kFunfairWidth = 36;
constexpr double kMostSwing = 100;          // how far the natural waterline may wander over one resort
constexpr double kSwing = 13;               // and how far it still does, either way, once the beach is laid out
constexpr double kNearEnough = 330;         // a resort needs a village or city within this distance
constexpr double kHalfCity = region_size / 2.0;
constexpr double kSecondStreet = 128;       // the streets that leave a city; see the atlas
constexpr int kTurnIn = 13;                 // a lane faces a city street this far before it
constexpr double kLaneGrade = 0.16;

struct Point {
    double x, z;
};

// Where a lane may end: on a road, or at the edge of a city where a street begins. A lane enters a street straight on,
// so it first makes for a point in front of it.
struct End {
    double x, z, height;
    Point before;
};

// Tracks and footpaths end where a resort needs the room; bigger roads do not.
bool gives_way(RoadKind kind) { return kind == RoadKind::dirt || kind == RoadKind::path; }

// A lane can neither end on these nor cross them.
bool is_closed(RoadKind kind) { return kind == RoadKind::freeway || kind == RoadKind::ramp || kind == RoadKind::rail; }

struct Site {
    double score = -1e9;
    Dir sea = Dir::south;
    int u0 = 0, length = 0;
    std::vector<double> shore;  // every kStep blocks
    double level = 0;
};

class Finder {
public:
    Finder(const Atlas& atlas, int rx, int rz) : atlas_(atlas), rx_(rx), rz_(rz), seed_(hash_at(stream_seed(atlas.seed(), "resorts"), rx, 0, rz)) {
        for (int k = 0; k <= kCells; ++k) {
            for (int i = 0; i <= kCells; ++i) {
                const double h = atlas.ground(rx * region_size + i * kStep + 0.5, rz * region_size + k * kStep + 0.5);
                ground_[index(i, k)] = h;
                wet_cells_ += h < sea_level ? 1 : 0;
            }
        }
    }

    Coast find() {
        Coast coast;
        constexpr int kLeastSea = 250;  // cells; a pond is not a sea
        if (wet_cells_ < kLeastSea || atlas_.city(rx_, rz_)) {
            return coast;
        }
        roads_ = atlas_.roads(rx_, rz_);
        built_ = atlas_.built_up(rx_, rz_);
        sights_ = atlas_.sights(rx_, rz_);
        look_for_places();
        Rng rng(seed_);
        for (int count = 0; count < 2; ++count) {
            Site best;
            for (const Dir sea : all_dirs) {
                for (const int length : {184, 152, 124, 104}) {
                    for (int u0 = kEnds + 2; u0 + length + kEnds + 2 <= region_size; u0 += 2 * kStep) {
                        consider(sea, u0, length, coast, best);
                    }
                }
            }
            if (best.score < -900) {
                break;
            }
            // A second one only here and there, and always different from the first.
            if (count == 1 && !rng.chance(0.6)) {
                break;
            }
            if (auto resort = lay_out(best, rng)) {
                coast.resorts.push_back(std::move(*resort));
            } else {
                break;
            }
        }
        coast.lighthouse = lighthouse(coast);
        return coast;
    }

private:
    static std::size_t index(int i, int k) { return static_cast<std::size_t>(k * (kCells + 1) + i); }

    // u and v as in Resort, but counted from the region's corner on the sea side.
    static std::pair<int, int> local(Dir sea, int u, int v) {
        const Dir right = turn(sea, 3), back = opposite(sea);
        const int x = dx(right) * u + dx(back) * v, z = dz(right) * u + dz(back) * v;
        return {dx(right) + dx(back) > 0 ? x : region_size - 1 + x, dz(right) + dz(back) > 0 ? z : region_size - 1 + z};
    }
    double ground(Dir sea, int u, int v) const {
        const auto [x, z] = local(sea, std::clamp(u, 0, region_size - 1), std::clamp(v, 0, region_size - 1));
        return ground_[index((x + kStep / 2) / kStep, (z + kStep / 2) / kStep)];
    }

    // The middles of villages and the nearest points of cities.
    void look_for_places() {
        for (int x = rx_ - 1; x <= rx_ + 1; ++x) {
            for (int z = rz_ - 1; z <= rz_ + 1; ++z) {
                if (const auto village = atlas_.village(x, z)) {
                    villages_.push_back({village->x, village->z});
                } else if (const auto city = atlas_.city(x, z); city && city->character != Character::old_town) {
                    cities_.push_back(*city);
                }
            }
        }
    }
    static double to_city(const CitySite& city, double x, double z) {
        return std::hypot(std::max(0.0, std::abs(x - city.x) - kHalfCity), std::max(0.0, std::abs(z - city.z) - kHalfCity));
    }

    // Pulls the waterline towards its middle, and rounds off the corners left by looking only every few blocks.
    static void calm(std::vector<double>& shore) {
        const auto [low, high] = std::ranges::minmax(shore);
        const double middle = (low + high) / 2, scale = std::min(1.0, 2 * kSwing / std::max(1.0, high - low));
        const std::vector<double> before = shore;
        const int n = static_cast<int>(shore.size());
        for (int i = 0; i < n; ++i) {
            double sum = 0;
            constexpr int kRound = 4;
            for (int k = i - kRound; k <= i + kRound; ++k) {
                sum += before[static_cast<std::size_t>(std::clamp(k, 0, n - 1))];
            }
            shore[static_cast<std::size_t>(i)] = middle + (sum / (2 * kRound + 1) - middle) * scale;
        }
    }

    void consider(Dir sea, int u0, int length, const Coast& coast, Site& best) const {
        // Start from each place where the sea ends in the first column, and follow it along.
        for (int start = 60; start < region_size - 90; start += kStep) {
            if (!(ground(sea, u0, start - kStep) < sea_level && ground(sea, u0, start) >= sea_level)) {
                continue;
            }
            Site site{0, sea, u0, length, {}, 0};
            double at = start, low = start, high = start;
            bool good = true;
            int gaps = 0;
            for (int u = u0; u <= u0 + length && good; u += kStep) {
                double nearest = 1e9;
                for (int v = static_cast<int>(at) / kStep * kStep - 20; v <= at + 20; v += kStep) {
                    if (ground(sea, u, v - kStep) < sea_level && ground(sea, u, v) >= sea_level && std::abs(v - at) < std::abs(nearest - at)) {
                        nearest = v;
                    }
                }
                // A creek or a rock may break the line for a moment.
                constexpr int kMostGaps = 5;
                if (nearest > 1e8) {
                    good = ++gaps <= kMostGaps;
                } else {
                    at = nearest;
                }
                low = std::min(low, at);
                high = std::max(high, at);
                site.shore.push_back(at);
                good &= high - low <= kMostSwing;
            }
            if (!good) {
                continue;
            }
            calm(site.shore);
            low = std::ranges::min(site.shore);
            high = std::ranges::max(site.shore);
            if (low - 56 < 6 || high + kSand + 26 > region_size - kFromBorder) {
                continue;
            }
            // Open water in front, gentle land behind.
            double behind = 0, misfit = 0, depth = 0;
            int samples = 0, shallow = 0, sunk = 0;
            for (int u = u0; u <= u0 + length; u += 2 * kStep) {
                for (const int far : {24, 44, 64}) {
                    const double h = ground(sea, u, static_cast<int>(low) - far);
                    depth += sea_level - h;
                    shallow += h > sea_level - 0.5 ? 1 : 0;
                }
                for (const int far : {14, 34, 54}) {
                    const double h = ground(sea, u, static_cast<int>(high) + far);
                    behind += h;
                    misfit += std::abs(h - 67);
                    sunk += h < sea_level + 0.3 ? 1 : 0;
                    good &= h < 96;
                    ++samples;
                }
            }
            constexpr int kAllowed = 5;  // one sample in so many may be wrong; levelling the ground puts it right
            if (!good || shallow * 3 > samples || sunk * kAllowed > samples || depth / samples < 1.2 || misfit / samples > 14 || blocked(sea, u0, length, low, high, coast)) {
                continue;
            }
            site.level = behind / samples;
            const auto [mx, mz] = local(sea, u0 + length / 2, static_cast<int>(high) + 30);
            const double x = rx_ * region_size + mx, z = rz_ * region_size + mz;
            double away = 1e9;
            for (const Point& village : villages_) {
                away = std::min(away, std::hypot(x - village.x, z - village.z));
            }
            for (const CitySite& city : cities_) {
                away = std::min(away, to_city(city, x, z) - 40);
            }
            if (away > kNearEnough) {
                continue;
            }
            site.score = 0.22 * length - 1.2 * (high - low) - 1.6 * misfit / samples - away / 9 + 18 * sandiness(atlas_.seed(), x, z);
            if (site.score > best.score) {
                best = std::move(site);
            }
        }
    }

    // Such a track is the only way there, so it must stay.
    bool leads_to_a_sight(const Highway& road) const {
        const RoadPoint& end = road.points.back();
        return std::ranges::any_of(sights_, [&](const Sight& s) { return std::hypot(s.x - end.x, s.z - end.z) < 3; });
    }

    bool blocked(Dir sea, int u0, int length, double low, double high, const Coast& coast) const {
        const auto [ax, az] = local(sea, u0 - 20, static_cast<int>(low) - 78);
        const auto [bx, bz] = local(sea, u0 + length + 20, static_cast<int>(high) + kSand + kLeastDepth + 2);
        const double x0 = rx_ * region_size + std::min(ax, bx), x1 = rx_ * region_size + std::max(ax, bx);
        const double z0 = rz_ * region_size + std::min(az, bz), z1 = rz_ * region_size + std::max(az, bz);
        for (const auto& road : roads_) {
            if (gives_way(road->kind) && !leads_to_a_sight(*road)) {
                continue;
            }
            const double half = half_width_of(road->kind) + 3;
            for (const RoadPoint& p : road->points) {
                if (p.x > x0 - half && p.x < x1 + half && p.z > z0 - half && p.z < z1 + half) {
                    return true;
                }
            }
        }
        for (double z = z0; z <= z1; z += 6) {
            for (double x = x0; x <= x1; x += 6) {
                if (atlas_.by_river(x, z, 4)) {
                    return true;
                }
            }
        }
        for (const Footprint& other : built_) {
            constexpr double kApart = 4;
            if (x0 - kApart <= other.x1 && x1 + kApart >= other.x0 && z0 - kApart <= other.z1 && z1 + kApart >= other.z0) {
                return true;
            }
        }
        for (const Point& village : villages_) {
            constexpr double kSquare = 34;  // its middle and the houses round it
            if (std::hypot(village.x - std::clamp(village.x, x0, x1), village.z - std::clamp(village.z, z0, z1)) < kSquare) {
                return true;
            }
        }
        for (const Resort& other : coast.resorts) {
            const int far = other.length + 90;
            const auto [cx, cz] = local(sea, u0 + length / 2, static_cast<int>(high));
            if (std::hypot(rx_ * region_size + cx - other.wx(other.length / 2, other.promenade), rz_ * region_size + cz - other.wz(other.length / 2, other.promenade)) < far) {
                return true;
            }
        }
        return false;
    }

    bool reaches_something(const Resort& r, int v) const {
        const int ax = r.wx(0, r.promenade), az = r.wz(0, r.promenade), bx = r.wx(r.length - 1, v), bz = r.wz(r.length - 1, v);
        for (const Footprint& g : built_) {
            if (std::min(ax, bx) <= g.x1 && std::max(ax, bx) >= g.x0 && std::min(az, bz) <= g.z1 && std::max(az, bz) >= g.z0) {
                return true;
            }
        }
        for (const auto& road : roads_) {
            if (gives_way(road->kind) && !leads_to_a_sight(*road)) {
                continue;
            }
            for (const RoadPoint& p : road->points) {
                const int ox = static_cast<int>(std::floor(p.x)) - r.x, oz = static_cast<int>(std::floor(p.z)) - r.z;
                const Dir right = turn(r.sea, 3);
                const double u = ox * dx(right) + oz * dz(right), pv = -(ox * dx(r.sea) + oz * dz(r.sea)), half = half_width_of(road->kind);
                if (u > -half && u < r.length + half && pv > r.promenade && pv < v + half) {
                    return true;
                }
            }
        }
        return false;
    }

    std::optional<Resort> lay_out(const Site& site, Rng& rng) const {
        Resort r{};
        r.region_x = rx_;
        r.region_z = rz_;
        r.sea = site.sea;
        r.length = site.length;
        r.seed = rng.bits();
        const auto [x, z] = local(site.sea, site.u0, 0);
        r.x = rx_ * region_size + x;
        r.z = rz_ * region_size + z;
        int low = 1000, high = 0;
        for (int u = 0; u < site.length; ++u) {
            const auto i = static_cast<std::size_t>(u / kStep);
            const double v = lerp(site.shore[i], site.shore[i + 1], static_cast<double>(u % kStep) / kStep) + 1.6 * std::sin(u / 11.0 + static_cast<double>(r.seed % 7));
            r.shore.push_back(static_cast<int>(std::lround(v)));
            low = std::min(low, r.shore.back());
            high = std::max(high, r.shore.back());
        }
        r.promenade = high + kSand;
        r.back = r.promenade + kLeastDepth;
        while (r.back < std::min(r.promenade + kMostDepth, region_size - kFromBorder) && !reaches_something(r, r.back + 4)) {
            ++r.back;
        }

        const double mx = r.wx(site.length / 2, r.promenade), mz = r.wz(site.length / 2, r.promenade);
        bool by_city = false;
        for (const CitySite& city : cities_) {
            by_city |= to_city(city, mx, mz) < 170;
        }
        r.kind = atlas_.warmth(mx, mz) < kColdFrom ? ResortKind::winter_harbour : by_city ? ResortKind::city_beach : ResortKind::village_beach;

        // From one end to the other: car park, sand, marina; or the other way round.
        const bool mirrored = rng.chance(0.5);
        constexpr int kCarPark = 26, kMarina = 48;
        r.car_park_from = mirrored ? r.length - kCarPark : 0;
        r.car_park_to = r.car_park_from + kCarPark - 1;
        r.beach_from = 0;
        r.beach_to = r.length - 1;
        const bool marina = r.length >= 150 && rng.chance(r.kind == ResortKind::winter_harbour ? 0.8 : 0.6) && low - 50 > 8;
        r.sea_end = low - 34;
        if (marina) {
            r.marina_from = mirrored ? 0 : r.length - kMarina;
            r.marina_to = r.marina_from + kMarina - 1;
            (mirrored ? r.beach_from : r.beach_to) = mirrored ? kMarina : r.length - kMarina - 1;
            int sum = 0;
            for (int u = r.marina_from; u <= r.marina_to; ++u) {
                sum += r.shore[static_cast<std::size_t>(u)];
            }
            r.quay = sum / kMarina;
            r.sea_end = std::min(r.sea_end, r.quay - 46);
        }
        const int sand = r.beach_to - r.beach_from + 1;
        const int pier_end = r.promenade - kPier - kPierHead;
        if (pier_end > 8 && sand >= 100 && rng.chance(0.75)) {
            r.pier_at = (r.beach_from + r.beach_to) / 2 + rng.pick(-8, 8);
            r.funfair = r.kind != ResortKind::winter_harbour && rng.chance(r.kind == ResortKind::city_beach ? 0.85 : 0.6);
            r.sea_end = std::min(r.sea_end, pier_end - 2);
        }
        zones(r, low, rng);
        r.lane = lane(r);
        if (!r.lane) {
            return std::nullopt;
        }
        return r;
    }

    static void add(Resort& r, ZoneKind kind, int u0, int v0, int u1, int v1, int y) {
        const int ax = r.wx(u0, v0), az = r.wz(u0, v0), bx = r.wx(u1, v1), bz = r.wz(u1, v1);
        r.zones.push_back({kind, std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz), y});
    }

    static void zones(Resort& r, int low, Rng& rng) {
        const int p = r.promenade, behind = p + kPromenadeWidth + 1;
        add(r, ZoneKind::sand, r.beach_from, low, r.beach_to, p - 3, sea_level + 2);
        add(r, ZoneKind::promenade, 0, p, r.length - 1, p + kPromenadeWidth - 1, kPromenadeY);
        if (r.kind != ResortKind::winter_harbour) {
            const int side = r.pier_at > 0 ? r.pier_at - 6 : r.beach_to;
            add(r, ZoneKind::swimming, r.beach_from + 6, low - 24, side, low - 3, sea_level);
            if (r.pier_at > 0) {
                add(r, ZoneKind::swimming, r.pier_at + 6, low - 24, r.beach_to, low - 3, sea_level);
            }
        }
        if (r.pier_at > 0) {
            add(r, ZoneKind::pier, r.pier_at - 3, p - kPier, r.pier_at + 3, p - 1, kPromenadeY);
            const int half = r.funfair ? kFunfairWidth / 2 : 7;
            add(r, r.funfair ? ZoneKind::funfair : ZoneKind::pier, r.pier_at - half, p - kPier - (r.funfair ? kPierHead : 10), r.pier_at + half, p - kPier - 1, kPromenadeY);
        }
        if (r.marina_to > r.marina_from) {
            add(r, ZoneKind::marina, r.marina_from, r.quay, r.marina_to, p - 3, kQuayY);
        }
        add(r, ZoneKind::car_park, r.car_park_from, behind, r.car_park_to, r.back - 1, kPromenadeY);

        // Buildings and gardens fill the rest of the row behind the promenade.
        int u = r.car_park_from == 0 ? r.car_park_to + 3 : 1;
        const int end = r.car_park_from == 0 ? r.length - 2 : r.car_park_from - 3;
        const int deep = r.back - behind;
        bool hotel = deep >= 22 && (r.kind == ResortKind::city_beach || rng.chance(0.55));
        bool volleyball = r.kind != ResortKind::winter_harbour && rng.chance(0.75);
        int turn_of = rng.pick(0, 3);
        while (end - u >= 9) {
            const int room = end - u;
            if (hotel && room >= 31) {
                add(r, ZoneKind::hotel, u, behind + 3, u + 29, behind + 19, kPromenadeY);
                hotel = false;
                u += 33;
                continue;
            }
            switch (turn_of++ % 4) {
                case 0:
                    if (room >= 16) {
                        add(r, ZoneKind::cafe, u, behind, u + 14, behind + 15, kPromenadeY);
                        u += 18;
                        break;
                    }
                    [[fallthrough]];
                case 1:
                    add(r, ZoneKind::kiosk, u, behind, u + 6, behind + 5, kPromenadeY);
                    u += 10;
                    break;
                case 2: {
                    const int row = std::min(room / 6, rng.pick(4, 7));
                    if (row >= 2) {
                        add(r, ZoneKind::huts, u, behind, u + row * 6 - 2, behind + 5, kPromenadeY);
                        u += row * 6 + 2;
                        break;
                    }
                    [[fallthrough]];
                }
                default: {
                    const int wide = std::min(room, rng.pick(10, 18));
                    add(r, ZoneKind::garden, u, behind, u + wide - 1, std::min(behind + 17, r.back - 1), kPromenadeY);
                    u += wide + 2;
                }
            }
        }
        if (volleyball) {
            const int side = rng.chance(0.5) ? r.beach_from + 8 : r.beach_to - 26;
            add(r, ZoneKind::volleyball, side, p - 15, side + 17, p - 6, sea_level + 2);
        }
    }

    // A paved lane from the car park to the nearest road or city street that can be reached over dry, open land.
    std::shared_ptr<const Highway> lane(const Resort& r) const {
        const double cu = (r.car_park_from + r.car_park_to + 1) / 2.0;
        const auto start_at = [&](double beyond) {
            // The middle of the lane runs between two blocks, so turn the block's corner into its middle by hand.
            const Dir right = turn(r.sea, 3), back = opposite(r.sea);
            const double v = r.back + beyond;
            return Point{r.x + 0.5 + dx(right) * (cu - 0.5) + dx(back) * v, r.z + 0.5 + dz(right) * (cu - 0.5) + dz(back) * v};
        };
        const int room = region_size - r.back;
        const Point from = start_at(0), out = start_at(std::min(18, room - kTurnIn));
        const double x0 = rx_ * region_size, z0 = rz_ * region_size;
        const auto inside = [&](double x, double z, double margin) {
            return x >= x0 + margin && z >= z0 + margin && x <= x0 + region_size - margin && z <= z0 + region_size - margin;
        };
        std::vector<std::pair<double, End>> ends;
        for (const auto& road : roads_) {
            if (is_closed(road->kind) || road->kind == RoadKind::path) {
                continue;
            }
            for (std::size_t i = 0; i < road->points.size(); i += 6) {
                const RoadPoint& p = road->points[i];
                if (p.carried == Carried::ground && inside(p.x, p.z, 6) && !in_the_way(r, *road)) {
                    ends.push_back({std::hypot(p.x - out.x, p.z - out.z) + (road->kind == RoadKind::dirt ? 25 : 0), {p.x, p.z, p.height, {p.x, p.z}}});
                }
            }
        }
        for (const CitySite& city : cities_) {
            for (const double street : {-kSecondStreet, 0.0, kSecondStreet}) {
                for (const double side : {-kHalfCity, kHalfCity}) {
                    const double front = side + std::copysign(kTurnIn, side);
                    for (const End& end : {End{city.x + street, city.z + side, 0.0 + city.ground, {city.x + street, city.z + front}},
                                           End{city.x + side, city.z + street, 0.0 + city.ground, {city.x + front, city.z + street}}}) {
                        if (inside(end.x, end.z, -0.5)) {
                            ends.push_back({std::hypot(end.x - out.x, end.z - out.z), end});
                        }
                    }
                }
            }
        }
        std::ranges::stable_sort(ends, {}, [](const auto& end) { return end.first; });
        constexpr std::size_t kTries = 90;
        for (std::size_t i = 0; i < std::min(ends.size(), kTries); ++i) {
            if (ends[i].first > 380) {
                break;
            }
            if (auto road = pave(r, from, out, ends[i].second)) {
                return road;
            }
        }
        return nullptr;
    }

    std::shared_ptr<const Highway> pave(const Resort& r, Point from, Point out, const End& end) const {
        auto road = std::make_shared<Highway>();
        road->kind = RoadKind::paved;
        // A line through these corners, each of them rounded off.
        std::vector<Point> corners{from, out};
        const auto far = [](Point a, Point b) { return std::hypot(a.x - b.x, a.z - b.z); };
        if (far(end.before, {end.x, end.z}) > 1) {
            corners.push_back(end.before);
        }
        corners.push_back({end.x, end.z});
        const double height = end.height;
        double length = 0;
        for (std::size_t i = 1; i < corners.size(); ++i) {
            length += far(corners[i - 1], corners[i]);
        }
        const std::size_t bends = corners.size() - 2;
        const auto place = [&](double t) {
            const double at = std::clamp(t, 0.0, 1.0) * static_cast<double>(bends);
            const std::size_t i = std::min(static_cast<std::size_t>(at), bends - 1);
            const auto middle = [&](std::size_t k) { return Point{(corners[k].x + corners[k + 1].x) / 2, (corners[k].z + corners[k + 1].z) / 2}; };
            const Point a = i == 0 ? corners[0] : middle(i), b = corners[i + 1], c = i + 1 == bends ? corners.back() : middle(i + 1);
            const double s = at - static_cast<double>(i), p = (1 - s) * (1 - s), q = 2 * s * (1 - s), w = s * s;
            return Point{p * a.x + q * b.x + w * c.x, p * a.z + q * b.z + w * c.z};
        };
        const int count = static_cast<int>(length * 1.6);
        const double x0 = rx_ * region_size, z0 = rz_ * region_size;
        std::vector<double> land;
        double travelled = 0;
        int wet = 0;
        for (int i = 0; i <= count; ++i) {
            const Point p = place(static_cast<double>(i) / count), q = place((i + 0.5) / count), o = place((i - 0.5) / count);
            const double step = std::max(1e-6, std::hypot(q.x - o.x, q.z - o.z));
            if (i > 0) {
                travelled += std::hypot(p.x - road->points.back().x, p.z - road->points.back().z);
            }
            land.push_back(atlas_.ground(p.x, p.z));
            wet += land.back() < sea_level + 1 ? 1 : 0;
            // Not back through the resort.
            const int v = -((static_cast<int>(p.x) - r.x) * dx(r.sea) + (static_cast<int>(p.z) - r.z) * dz(r.sea));
            constexpr double kClear = 6.5;  // or part of the lane would lie in the next region, which knows nothing of it
            const double to_border = std::min({p.x - x0, p.z - z0, x0 + region_size - p.x, z0 + region_size - p.z});
            if (to_border < kClear && std::hypot(p.x - end.x, p.z - end.z) > kTurnIn + 2) {
                return nullptr;
            }
            if (wet > 40 || v < r.back - 1 || cannot_pass(p)) {
                return nullptr;
            }
            road->points.push_back({p.x, p.z, 0, (q.x - o.x) / step, (q.z - o.z) / step, travelled, Carried::ground});
        }
        const int n = count + 1;
        std::vector<double> h(land.size());
        const double step = travelled / count;
        for (int i = 0; i < n; ++i) {
            double sum = 0;
            constexpr int kSmooth = 16;
            for (int k = i - kSmooth; k <= i + kSmooth; ++k) {
                sum += land[static_cast<std::size_t>(std::clamp(k, 0, n - 1))];
            }
            const double least = land[static_cast<std::size_t>(i)] < sea_level + 1 ? sea_level + 6.0 : sea_level + 2.0;
            // Never further from either end than the steepest slope allows.
            const double grade = std::max(kLaneGrade, 1.15 * std::abs(height - kPromenadeY) / travelled);
            const double a = grade * step * i, b = grade * step * (count - i);
            h[static_cast<std::size_t>(i)] = std::clamp(std::max(sum / (2 * kSmooth + 1), least), std::max(kPromenadeY - a, height - b),
                                                        std::min(kPromenadeY + a, height + b));
        }
        if (std::abs(height - kPromenadeY) > 0.3 * travelled) {
            return nullptr;
        }
        road->x0 = road->z0 = 1e9;
        road->x1 = road->z1 = -1e9;
        for (int i = 0; i < n; ++i) {
            RoadPoint& p = road->points[static_cast<std::size_t>(i)];
            const double under = land[static_cast<std::size_t>(i)];
            p.height = h[static_cast<std::size_t>(i)];
            p.carried = i > 28 && i < n - 12 && (p.height - under > 5 || under < sea_level + 1) ? Carried::bridge : Carried::ground;
            constexpr double kMargin = 60;
            road->x0 = std::min(road->x0, p.x - kMargin);
            road->z0 = std::min(road->z0, p.z - kMargin);
            road->x1 = std::max(road->x1, p.x + kMargin);
            road->z1 = std::max(road->z1, p.z + kMargin);
        }
        return road;
    }

    // Freeways, ramps and railways have no crossing for it, and nothing that is built may lie in its way.
    bool cannot_pass(Point p) const {
        constexpr double kRoom = 6;
        if (std::ranges::any_of(built_, [&](const Footprint& g) { return p.x > g.x0 - kRoom && p.x < g.x1 + kRoom && p.z > g.z0 - kRoom && p.z < g.z1 + kRoom; })) {
            return true;
        }
        for (const auto& road : roads_) {
            if (!is_closed(road->kind) || p.x < road->x0 || p.x > road->x1 || p.z < road->z0 || p.z > road->z1) {
                continue;
            }
            for (std::size_t i = 0; i < road->points.size(); i += 3) {
                if (std::hypot(p.x - road->points[i].x, p.z - road->points[i].z) < half_width_of(road->kind) + 8) {
                    return true;
                }
            }
        }
        return false;
    }

    // The place that sticks out furthest into the sea.
    std::optional<Lighthouse> lighthouse(const Coast& coast) const {
        double best = 0;
        std::optional<Lighthouse> found;
        for (int k = 5; k < kCells - 4; k += 2) {
            for (int i = 5; i < kCells - 4; i += 2) {
                const double h = ground_[index(i, k)];
                if (h < 66 || h > 100) {
                    continue;
                }
                int sea = 0;
                double lx = 0, lz = 0;
                for (int a = 0; a < 16; ++a) {
                    const double angle = a * std::numbers::pi / 8;
                    const int ox = static_cast<int>(std::lround(std::cos(angle) * 9)), oz = static_cast<int>(std::lround(std::sin(angle) * 9));
                    const int xi = i + ox, zk = k + oz;
                    const bool in = xi >= 0 && zk >= 0 && xi <= kCells && zk <= kCells;
                    const double there = in ? ground_[index(xi, zk)] : h;
                    sea += there < sea_level - 1 ? 1 : 0;
                    lx += there >= sea_level ? ox : 0;
                    lz += there >= sea_level ? oz : 0;
                }
                double rough = 0;
                for (const auto& [ox, oz] : {std::pair{2, 0}, std::pair{-2, 0}, std::pair{0, 2}, std::pair{0, -2}}) {
                    rough = std::max(rough, std::abs(ground_[index(i + ox, k + oz)] - h));
                }
                const double score = sea + (h - 66) * 0.15 - rough * 0.5;
                const double x = rx_ * region_size + i * kStep, z = rz_ * region_size + k * kStep;
                if (sea < 8 || score <= best || rough > 9 || !clear(x, z, coast)) {
                    continue;
                }
                best = score;
                found = Lighthouse{static_cast<int>(x), static_cast<int>(h), static_cast<int>(z),
                                   std::abs(lx) > std::abs(lz) ? (lx > 0 ? Dir::east : Dir::west) : (lz > 0 ? Dir::south : Dir::north)};
            }
        }
        return found;
    }

    bool clear(double x, double z, const Coast& coast) const {
        for (const auto& road : roads_) {
            for (std::size_t i = 0; i < road->points.size(); i += 4) {
                if (std::hypot(x - road->points[i].x, z - road->points[i].z) < half_width_of(road->kind) + 24) {
                    return false;
                }
            }
        }
        constexpr double kLighthouse = 24;
        if (std::ranges::any_of(built_, [&](const Footprint& g) { return x + kLighthouse >= g.x0 && x - kLighthouse <= g.x1 && z + kLighthouse >= g.z0 && z - kLighthouse <= g.z1; })) {
            return false;
        }
        return std::ranges::none_of(coast.resorts, [&](const Resort& r) {
            return std::hypot(x - r.wx(r.length / 2, r.promenade), z - r.wz(r.length / 2, r.promenade)) < r.length / 2.0 + 70;
        });
    }

    const Atlas& atlas_;
    int rx_, rz_;
    std::uint64_t seed_;
    std::array<double, static_cast<std::size_t>((kCells + 1) * (kCells + 1))> ground_{};
    int wet_cells_ = 0;
    std::vector<std::shared_ptr<const Highway>> roads_;
    std::vector<Footprint> built_;
    std::vector<Sight> sights_;
    std::vector<Point> villages_;
    std::vector<CitySite> cities_;
};

}  // namespace

bool in_the_way(const Resort& resort, const Highway& road) {
    if (!gives_way(road.kind)) {
        return false;
    }
    return std::ranges::any_of(road.points, [&](const RoadPoint& p) {
        const int ox = static_cast<int>(std::floor(p.x)) - resort.x, oz = static_cast<int>(std::floor(p.z)) - resort.z;
        const Dir right = turn(resort.sea, 3);
        const int u = ox * dx(right) + oz * dz(right), v = -(ox * dx(resort.sea) + oz * dz(resort.sea));
        constexpr int kClear = 8;
        return u > -kClear && u < resort.length + kClear && v > resort.sea_end && v < resort.back + kClear;
    });
}

Coast find_coast(const Atlas& atlas, int region_x, int region_z) {
    const auto finder = std::make_unique<Finder>(atlas, region_x, region_z);  // too large for the stack
    return finder->find();
}
