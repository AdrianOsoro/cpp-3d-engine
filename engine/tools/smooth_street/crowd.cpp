#include "engine/tools/smooth_street/crowd.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <utility>

#include "engine/tools/smooth_street/land.hpp"
#include "engine/tools/smooth_street/sight.hpp"
#include "engine/tools/smooth_street/station.hpp"
#include "engine/tools/smooth_street/town.hpp"

namespace street {

namespace {

constexpr double kReach = 95;      // metres from the crossing in which there are people
constexpr double kCell = 0.2;
constexpr std::size_t kMoments = 161;
constexpr int kCells = static_cast<int>(2 * kReach / kCell);
constexpr double kRoom = 0.36;     // from a person's middle to whatever stands there
constexpr double kBetween = 0.60;  // from one's middle to another's
constexpr Point kCrossing{3, -12.5};

float turn_to(Point way) { return static_cast<float>(std::atan2(-way.x, -way.z)); }

// So many metres along the whole way, and where one looks there.
std::pair<Point, Point> place_on(const Passer& one, double gone) {
    const std::array corners{one.from, one.into, one.into + one.back, one.from + one.back, one.from};
    for (std::size_t i = 0; i + 1 < corners.size(); ++i) {
        const Point way = corners[i + 1] - corners[i];
        const double long_ = length(way);
        if (long_ > 0 && (gone <= long_ || i + 2 == corners.size())) {
            return {corners[i] + way * std::min(gone / long_, 1.0), way};
        }
        gone -= long_;
    }
    return {one.from, one.into - one.from};
}

// What somebody does who walks, and who waits, by lot.
Doing on_the_way(float lot) { return lot < 0.09F ? Doing::reads : lot < 0.13F ? Doing::calls : lot < 0.22F ? Doing::drinks : lot < 0.42F ? Doing::carries : Doing::nothing; }
Doing while_waiting(float lot) { return lot < 0.27F ? Doing::reads : lot < 0.50F ? Doing::looks : lot < 0.64F ? Doing::pockets : lot < 0.76F ? Doing::folded : lot < 0.86F ? Doing::drinks : lot < 0.92F ? Doing::calls : Doing::nothing; }

// One who looks for room in the street, and keeps what was found.
class Finder {
public:
    Finder(const Town& town, const MapCut& cut, const Land& land) : land_(land), beside_(cut), full_(static_cast<std::size_t>(kCells) * kCells), heights_(full_.size(), std::numeric_limits<float>::quiet_NaN()) {
        for (const Built& built : town.built) {
            if (built.casts) {
                mark(built.solid, {});
            }
        }
        for (const Stamp& stamp : town.stamps) {
            for (const Stand& stand : stamp.stands) {
                if (stamp.casts && std::abs(stand.at.x) < kReach + 12 && std::abs(stand.at.z) < kReach + 12) {
                    mark(stamp.solid, stand);
                }
            }
        }
        for (const Parked& car : town.parked) {  // it is not among the shapes
            const Point at{static_cast<double>(car.at.x), static_cast<double>(car.at.z)}, ahead{-std::sin(static_cast<double>(car.turn)), -std::cos(static_cast<double>(car.turn))};
            for (double a = -2.7; a <= 2.7; a += kCell / 2) {
                for (double b = -1.1; b <= 1.1; b += kCell / 2) {
                    fill(at + ahead * a + right_of(ahead) * b);
                }
            }
        }
    }

    // False if there is no room for it.
    bool add(Passer one) {
        constexpr double kStep = 0.25;
        const int parts = one.walks() ? static_cast<int>(std::ceil(one.whole() / kStep)) : 1;
        for (int i = 0; i <= parts; ++i) {
            const Point at = place_on(one, one.whole() * i / parts).first;
            if (!is_free(at)) {
                return false;
            }
            one.heights.push_back(static_cast<float>(foot(at)));
        }
        return keep(std::move(one));
    }
    bool add_at(Vec3 at, float faces, std::uint32_t seed) {  // where no ground is known: on steps
        const Point p{static_cast<double>(at.x), static_cast<double>(at.z)};
        return keep({.from = p, .into = p, .faces = faces, .seed = seed, .heights = {at.y}});
    }
    std::vector<Passer> take() { return std::move(all_); }
    int count() const { return static_cast<int>(all_.size()); }

private:
    bool keep(Passer one) {
        if (one.doing == Doing::nothing) {
            one.doing = one.walks() ? on_the_way(chance(one.seed, 840)) : while_waiting(chance(one.seed, 841));
        }
        std::array<std::array<float, 2>, kMoments> own{};
        for (std::size_t i = 0; i < kMoments; ++i) {
            const Vec3 at = stance_of(one, static_cast<double>(i) * kClearFor / (kMoments - 1)).at;
            own[i] = {at.x, at.z};
        }
        constexpr auto kLeast = static_cast<float>(kBetween * kBetween);
        for (const auto& other : taken_) {
            for (std::size_t i = 0; i < kMoments; ++i) {
                const float x = own[i][0] - other[i][0], z = own[i][1] - other[i][1];
                if (x * x + z * z < kLeast) {
                    return false;
                }
            }
        }
        taken_.push_back(own);
        all_.push_back(std::move(one));
        return true;
    }
    static int cell(double metres) { return static_cast<int>(std::floor((metres + kReach) / kCell)); }
    static bool is_in(int i, int j) { return i >= 0 && i < kCells && j >= 0 && j < kCells; }
    static std::size_t number(int i, int j) { return static_cast<std::size_t>(j) * kCells + static_cast<std::size_t>(i); }
    double foot(Point at) const {
        const Land::Under under = land_.under(at);
        return under.stop < 0 ? land_.height(at) + kStopHigh - kKerbHigh : under.road < 0 ? land_.road_height(at) : land_.height(at);
    }
    void fill(Point at) {
        if (is_in(cell(at.x), cell(at.z))) {
            full_[number(cell(at.x), cell(at.z))] = 1;
        }
    }
    void fill(Vec3 at) {
        constexpr float kStepsOver = 0.2F, kHead = 1.9F;
        const Point p{static_cast<double>(at.x), static_cast<double>(at.z)};
        const int i = cell(p.x), j = cell(p.z);
        if (!is_in(i, j) || full_[number(i, j)] != 0) {
            return;
        }
        float& ground = heights_[number(i, j)];
        if (std::isnan(ground)) {
            ground = static_cast<float>(foot(p));
        }
        if (at.y > ground + kStepsOver && at.y < ground + kHead) {
            full_[number(i, j)] = 1;
        }
    }
    void mark(const Solid& solid, const Stand& stand) {
        constexpr float kApart = 0.15F, kLowest = 3, kHighest = 16;  // above the sea: nobody walks higher or lower here
        const float s = std::sin(stand.turn), c = std::cos(stand.turn);
        const auto put = [&](Vec3 v) { return stand.at + Vec3{v.x * c + v.z * s, v.y, v.z * c - v.x * s} * stand.size; };
        for (const engine::Shape& shape : solid.shapes) {
            for (std::size_t i = 0; i + 2 < shape.triangles.size(); i += 3) {
                const Vec3 a = put(shape.corners[shape.triangles[i]].at), b = put(shape.corners[shape.triangles[i + 1]].at), d = put(shape.corners[shape.triangles[i + 2]].at);
                constexpr auto kFar = static_cast<float>(kReach);
                if (std::max({a.y, b.y, d.y}) < kLowest || std::min({a.y, b.y, d.y}) > kHighest || std::min({a.x, b.x, d.x}) > kFar || std::max({a.x, b.x, d.x}) < -kFar || std::min({a.z, b.z, d.z}) > kFar || std::max({a.z, b.z, d.z}) < -kFar) {
                    continue;
                }
                const Vec3 ab = b - a, ad = d - a;
                const int n = std::clamp(static_cast<int>(engine::length(ab) / kApart) + 1, 1, 1500), m = std::clamp(static_cast<int>(engine::length(ad) / kApart) + 1, 1, 1500);
                for (int u = 0; u <= n; ++u) {
                    for (int v = 0; v * n + u * m <= n * m; ++v) {
                        fill(a + ab * (static_cast<float>(u) / static_cast<float>(n)) + ad * (static_cast<float>(v) / static_cast<float>(m)));
                    }
                }
            }
        }
    }
    bool is_free(Point at) const {
        const Land::Under under = land_.under(at);
        constexpr float kFromKerb = 0.35F;
        if (under.stop > -kFromKerb && (under.stop < kFromKerb || under.road < kFromKerb) && !is_where_one_crosses(at)) {
            return false;
        }
        const int reach = static_cast<int>(std::ceil(kRoom / kCell)), i = cell(at.x), j = cell(at.z);
        for (int dj = -reach; dj <= reach; ++dj) {
            for (int di = -reach; di <= reach; ++di) {
                if (!is_in(i + di, j + dj) || (full_[number(i + di, j + dj)] != 0 && std::hypot(di, dj) * kCell < kRoom + kCell / 2)) {
                    return false;
                }
            }
        }
        return beside_.covered_to(at) < land_.height(at) + 2.3;
    }
    const Land& land_;
    Neighbours beside_;
    std::vector<std::uint8_t> full_;
    std::vector<float> heights_;
    std::vector<Passer> all_;
    std::vector<std::array<std::array<float, 2>, kMoments>> taken_;  // where each of them is, moment by moment
};

}  // namespace

bool is_where_one_crosses(Point at) {
    const double u = std::abs(dot(at - kCrossing, kAlongFlinders)), v = std::abs(dot(at - kCrossing, kAlongSwanston));
    const auto between = [](double x) { return x > 13.8 && x < 17.2; };
    return (between(u) && v < 24) || (between(v) && u < 24);
}

Stance stance_of(const Passer& one, double seconds) {
    if (!one.walks()) {
        return {{static_cast<float>(one.from.x), one.heights.front(), static_cast<float>(one.from.z)}, one.faces};
    }
    const double gone = std::fmod(static_cast<double>(one.gone) + seconds * static_cast<double>(one.pace), one.whole()), x = gone / one.whole() * static_cast<double>(one.heights.size() - 1);
    const auto [at, way] = place_on(one, gone);
    const auto i = std::min(static_cast<std::size_t>(x), one.heights.size() - 2);
    return {{static_cast<float>(at.x), std::lerp(one.heights[i], one.heights[i + 1], static_cast<float>(x - static_cast<double>(i))), static_cast<float>(at.z)}, turn_to(way)};
}

std::vector<Passer> find_passers(const Town& town, const MapCut& cut, const Land& land, int most) {
    Finder finder(town, cut, land);
    std::uint32_t seed = 0;
    const auto lot = [&](std::uint32_t kind) { return static_cast<double>(chance(seed, 800 + kind)); };
    const auto pace = [&] { return static_cast<float>(1.05 + 0.5 * lot(9)); };
    const auto try_for = [&](int wanted, int tries, const std::function<bool()>& one) {
        for (int found = 0, i = 0; found < wanted && i < tries; ++i) {
            ++seed;
            found += one() ? 1 : 0;
        }
    };
    // On the steps under the clocks, where all of Melbourne meets.
    for (int i = 0; i < 22; ++i) {
        ++seed;
        finder.add_at(on_steps(static_cast<float>(4.2 + 8.3 * lot(0)), static_cast<int>(7.9 * lot(1))), steps_face() + static_cast<float>(1.6 * (lot(2) - 0.5)), seed);
    }
    // Over the road, those who go there on one side and those who come on the other: most along Swanston Street, for there it is green.
    for (int band = 0; band < 8; ++band) {
        const bool along_swanston = band < 4, outer = band % 2 == 0;
        const Point way = along_swanston ? kAlongSwanston : kAlongFlinders, aside = along_swanston ? kAlongFlinders : kAlongSwanston;
        const double side = band % 4 < 2 ? -1 : 1, half_wide = outer ? 1.45 : 0.72;
        const int wanted = most * (along_swanston ? 10 : 3) / 150;
        for (int i = 0; i < 400; ++i) {
            ++seed;
            const Point middle = kCrossing + aside * (side * (15.3 + 0.8 * (lot(1) - 0.5))) + way * (2 * (lot(2) - 0.5));
            const double half = 12 + 3.5 * lot(3) - (outer ? 0 : 0.8);
            Passer one{.from = middle - way * half - aside * half_wide, .into = middle + way * half - aside * half_wide, .back = aside * (2 * half_wide), .pace = static_cast<float>(1.15 + 0.3 * lot(4)), .heights = {}};
            const std::uint32_t first = seed;
            int found = 0;
            for (double gone = 0; gone < one.whole() - 1; gone += 0.95 + one.whole() / wanted * 1.1 * static_cast<double>(chance(++seed, 830))) {
                one.gone = static_cast<float>(gone), one.seed = seed;
                found += finder.add(one) ? 1 : 0;
                if (found == 0) {
                    break;  // something stands in the way
                }
            }
            if (found > 0) {
                break;
            }
            seed = first;
        }
    }
    const auto somewhere = [&] {  // most near the crossing
        const double away = 14 + (kReach - 18) * lot(0) * lot(0), turn = lot(1) * 2 * std::numbers::pi;
        return kCrossing + Point{away * std::cos(turn), away * std::sin(turn)};
    };
    // Two, three or four who stand together: one speaks.
    constexpr std::array kInCompany{Doing::talks, Doing::listens, Doing::folded, Doing::pockets};
    try_for(most / 14, 1500, [&] {
        const Point middle = somewhere();
        const int count = 2 + static_cast<int>(2.6 * lot(2));
        const double turned_by = lot(3) * 6.28, radius = count == 2 ? 0.42 : 0.55;
        int stand = 0;
        for (int i = 0; i < count; ++i) {
            const double a = turned_by + i * 2 * std::numbers::pi / count;
            const Point off{radius * std::cos(a), radius * std::sin(a)};
            stand += finder.add({.from = middle + off, .into = middle + off, .faces = turn_to(off * -1) + static_cast<float>(0.5 * (static_cast<double>(chance(seed, 820 + static_cast<std::uint32_t>(i))) - 0.5)), .seed = seed * 7 + static_cast<std::uint32_t>(i), .doing = kInCompany[static_cast<std::size_t>(i)], .heights = {}}) ? 1 : 0;
        }
        return stand > 1;
    });
    // At the kerb until it is green, and at the stops until the tram comes: looking at the road.
    try_for(most / 4, 40000, [&] {
        const Point at = somewhere();
        const Land::Under under = land.under(at);
        const bool stop = under.stop < -0.4F && under.stop > -2.2F, kerb = under.road > 0.5F && under.road < 1.8F && length(at - kCrossing) < 32;
        if (!stop && !kerb) {
            return false;
        }
        constexpr double kStep = 0.3;
        const auto to_edge = [&](Point p) { const Land::Under u = land.under(p); return static_cast<double>(stop ? -u.stop : u.road); };
        const Point down{to_edge(at + Point{kStep, 0}) - to_edge(at - Point{kStep, 0}), to_edge(at + Point{0, kStep}) - to_edge(at - Point{0, kStep})};
        return length(down) > 0.1 && finder.add({.from = at, .into = at, .faces = turn_to(down * -1) + static_cast<float>(1.4 * (lot(5) - 0.5)), .seed = seed, .heights = {}});
    });
    // All others walk along the footpaths.
    try_for(most - finder.count(), 30000, [&] {
        const Point at = somewhere();
        const bool flinders = lot(2) < 0.5;
        const double lean = 0.10 * (lot(3) - 0.5), half = 3.5 + 8 * lot(4);
        Point way = flinders ? kAlongFlinders + kAlongSwanston * lean : kAlongSwanston + kAlongFlinders * lean;
        way = way * (lot(5) < 0.5 ? half : -half);
        return finder.add({.from = at - way, .into = at + way, .pace = pace(), .gone = static_cast<float>(1.9 * half * lot(6)), .seed = seed, .heights = {}});
    });
    return finder.take();
}

}  // namespace street
