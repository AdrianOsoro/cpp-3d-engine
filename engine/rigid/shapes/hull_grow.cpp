// Quickhull in the published form: Barber, Dobkin and Huhdanpaa, "The Quickhull Algorithm for Convex Hulls", ACM Transactions on Mathematical Software 22,
// 1996. Different here: points are whole numbers, so that nothing has to be guessed near a plane, and the farthest point of all comes first, so that the hull
// is a good one whenever it has to stop.
#include "engine/rigid/shapes/hull_grow.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <tuple>
#include <utility>

namespace engine::rigid::hulls {

namespace {

constexpr int kGrid = 28;  // bits of a coordinate

std::size_t at(int i) { return static_cast<std::size_t>(i); }

struct Side : Triangle {
    std::vector<int> outside;  // points above it, each kept by one triangle only
    int far = -1;              // the farthest of them,
    double far_by = 0;         // and how far
    bool gone = false;
};
struct Rim {
    int from, to, beside;  // an edge between what the new point sees and what it does not, and the triangle beyond
};

class Growing {
public:
    explicit Growing(std::span<const Spot> points) : points_(points), uses_(points.size(), 0) {}

    void begin(const std::array<int, 4>& c) {
        const auto [a, b, d, e] = c;
        add(a, b, d), add(b, a, e), add(d, b, e), add(a, d, e);
        sides_[0].beside = {1, 2, 3}, sides_[1].beside = {0, 3, 2}, sides_[2].beside = {0, 1, 3}, sides_[3].beside = {0, 2, 1};
        std::vector<int> all(points_.size());
        std::iota(all.begin(), all.end(), 0);
        share_out(all, 0);
    }
    int corners() const { return corners_; }
    // The triangle with the farthest point, if that is farther than `least`; else -1.
    int farthest(double least) const {
        int best = -1;
        for (int i = 0; i < static_cast<int>(sides_.size()); ++i) {
            const Side& s = sides_[at(i)];
            if (!s.gone && s.far >= 0 && s.far_by > least) {
                best = i, least = s.far_by;
            }
        }
        return best;
    }
    // Takes in the farthest point of this triangle: all that it sees goes, and what lies round that gets triangles with the new point.
    void take(int side) {
        const int point = sides_[at(side)].far;
        rim_.clear(), seen_.assign(1, side);
        sides_[at(side)].gone = true;
        std::vector<int> homeless;
        for (std::size_t next = 0; next < seen_.size(); ++next) {
            const Side& s = sides_[at(seen_[next])];
            for (std::size_t i = 0; i < 3; ++i) {
                Side& beyond = sides_[at(s.beside[i])];
                if (beyond.gone) {
                    continue;
                }
                if (above(points_, beyond, point) > 0) {
                    beyond.gone = true;
                    seen_.push_back(s.beside[i]);
                }
            }
        }
        for (const int i : seen_) {
            Side& s = sides_[at(i)];
            for (std::size_t k = 0; k < 3; ++k) {
                if (!sides_[at(s.beside[k])].gone) {
                    rim_.push_back({s.corner[k], s.corner[(k + 1) % 3], s.beside[k]});
                }
                corners_ -= --uses_[at(s.corner[k])] == 0 ? 1 : 0;
            }
            homeless.insert(homeless.end(), s.outside.begin(), s.outside.end());
            s.outside = {};
        }
        const int first = static_cast<int>(sides_.size());
        for (const Rim& r : rim_) {
            const int now = static_cast<int>(sides_.size());
            add(r.from, r.to, point);
            const auto starts = std::ranges::find(rim_, r.to, &Rim::from), ends = std::ranges::find(rim_, r.from, &Rim::to);
            sides_.back().beside = {r.beside, first + static_cast<int>(starts - rim_.begin()), first + static_cast<int>(ends - rim_.begin())};
            Side& beyond = sides_[at(r.beside)];
            beyond.beside[at(static_cast<int>(std::ranges::find(beyond.corner, r.to) - beyond.corner.begin()))] = now;  // its edge runs the other way
        }
        share_out(homeless, first);
    }
    std::vector<Triangle> surface() const {
        std::vector<int> name(sides_.size(), -1);
        std::vector<Triangle> all;
        for (std::size_t i = 0; i < sides_.size(); ++i) {
            if (!sides_[i].gone) {
                name[i] = static_cast<int>(all.size());
                all.push_back(sides_[i]);
            }
        }
        for (Triangle& t : all) {
            for (int& b : t.beside) {
                b = name[at(b)];
            }
        }
        return all;
    }

private:
    void add(int a, int b, int c) {
        Side s;
        s.corner = {a, b, c};
        s.out = cross(points_[at(b)] - points_[at(a)], points_[at(c)] - points_[at(a)]);
        sides_.push_back(std::move(s));
        for (const int corner : {a, b, c}) {
            corners_ += uses_[at(corner)]++ == 0 ? 1 : 0;
        }
    }
    // Each point goes to the triangle from `first` on above which it is highest. One that is above none is inside for good.
    void share_out(const std::vector<int>& points, int first) {
        for (const int p : points) {
            int best = -1;
            double high = 0;
            for (int i = first; i < static_cast<int>(sides_.size()); ++i) {
                if (const double by = above(points_, sides_[at(i)], p); by > high) {
                    best = i, high = by;
                }
            }
            if (best >= 0) {
                Side& s = sides_[at(best)];
                s.outside.push_back(p);
                if (high > s.far_by || (high == s.far_by && p < s.far)) {
                    s.far = p, s.far_by = high;
                }
            }
        }
    }

    std::span<const Spot> points_;
    std::vector<int> uses_;  // triangles at each point
    std::vector<Side> sides_;
    std::vector<Rim> rim_;
    std::vector<int> seen_;
    int corners_ = 0;
};

}  // namespace

double length(Spread a) { return std::sqrt(dot(a, a)); }

double above(std::span<const Spot> points, const Triangle& triangle, int point) {
    const Spot d = points[at(point)] - points[at(triangle.corner[0])], n = triangle.out;
    const Spread dd = spread(d), nn = spread(n);
    const double x = nn.x * dd.x, y = nn.y * dd.y, z = nn.z * dd.z, sum = x + y + z;
    if (std::abs(sum) > 0x1p-50 * (std::abs(x) + std::abs(y) + std::abs(z))) {  // more than all that was rounded away
        return sum / length(nn);
    }
    // Exactly, in two halves: n is below 2^60 and d at most 2^29, so neither half comes near 2^63.
    constexpr std::int64_t kLow = 0xffffffff;
    std::int64_t high = (n.x >> 32) * d.x + (n.y >> 32) * d.y + (n.z >> 32) * d.z, low = (n.x & kLow) * d.x + (n.y & kLow) * d.y + (n.z & kLow) * d.z;
    high += low >> 32, low &= kLow;
    return (static_cast<double>(high) * 0x1p32 + static_cast<double>(low)) / length(nn);
}

Cloud cloud_of(std::span<const Vec3> points) {
    Cloud cloud;
    float most = 0;
    for (const Vec3 p : points) {
        most = std::max({most, std::abs(p.x), std::abs(p.y), std::abs(p.z)});
    }
    cloud.most = static_cast<double>(most);
    int bits = 0;
    (void)std::frexp(cloud.most, &bits);  // most < 2^bits
    cloud.step = std::ldexp(1.0, bits - kGrid);
    const auto whole = [&](float v) { return static_cast<std::int64_t>(std::floor(static_cast<double>(v) / cloud.step + 0.5)); };
    cloud.at.reserve(points.size());
    for (const Vec3 p : points) {
        cloud.at.push_back({whole(p.x), whole(p.y), whole(p.z)});
    }
    std::ranges::sort(cloud.at);
    const auto twice = std::ranges::unique(cloud.at);
    cloud.at.erase(twice.begin(), twice.end());
    return cloud;
}

Start start_of(std::span<const Spot> points) {
    Start s;  // its first corner is the first point: of those farthest to the west one that is a corner for certain
    const auto farthest = [&](const auto& how_far) {
        int best = 0;
        double far = 0;
        for (int i = 0; i < static_cast<int>(points.size()); ++i) {
            if (const double by = how_far(i); by > far) {
                best = i, far = by;
            }
        }
        return std::pair(best, far);
    };
    const auto from_first = [&](int i) { return points[at(i)] - points[0]; };
    std::tie(s.corner[1], s.length) = farthest([&](int i) { return length(spread(from_first(i))); });
    if (s.length == 0) {
        return s;
    }
    std::tie(s.corner[2], s.width) = farthest([&](int i) { return length(spread(cross(from_first(s.corner[1]), from_first(i)))) / s.length; });
    if (s.width == 0) {
        return s;
    }
    const Triangle base{.corner = {0, s.corner[1], s.corner[2]}, .beside = {}, .out = cross(from_first(s.corner[1]), from_first(s.corner[2]))};
    std::tie(s.corner[3], s.height) = farthest([&](int i) { return std::abs(above(points, base, i)); });
    if (above(points, base, s.corner[3]) > 0) {  // it has to lie below the first triangle
        std::swap(s.corner[1], s.corner[2]);
    }
    return s;
}

Grown grow(std::span<const Spot> points, const Start& start, double least, int most) {
    Growing hull(points);
    hull.begin(start.corner);
    int side = hull.farthest(least);
    for (; side >= 0 && hull.corners() < most; side = hull.farthest(least)) {
        hull.take(side);
    }
    return {hull.surface(), side >= 0};
}

}  // namespace engine::rigid::hulls
