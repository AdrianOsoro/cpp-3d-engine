#include "engine/rigid/shapes/hull.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "engine/rigid/shapes/ground_search.hpp"
#include "engine/rigid/shapes/hull_faces.hpp"
#include "engine/rigid/shapes/hull_grow.hpp"

namespace engine::rigid {

namespace {

using hulls::Spot;
using hulls::Spread;

constexpr double kFlat = 12 * 0x1p-23;  // of the largest coordinate: a corner nearer to a plane than that lies in it. A float of each of four points may be off
constexpr double kLost = 4;             // times that, and a point that is left out is missed
constexpr double kThin = 16 * kFlat;    // what is thinner is a sheet
constexpr double kShortest = 1e-5, kLongest = 1e5;  // metres: beyond that a float no longer holds the weight of every stuff

void refuse(const std::string& why) { throw std::invalid_argument("no hull goes round these points: " + why); }

struct Filled {
    double volume = 0;
    Spread middle;
    InertiaTable inertia{};  // about the middle, for a density of 1
};
// The sum over the tetrahedra between one corner and each triangle: Kallay, "Computing the Moment of Inertia of a Solid Defined by a Triangle Mesh", Journal of
// Graphics Tools 11, 2006. It is the exact integral.
Filled fill(const std::vector<Spot>& points, const std::vector<hulls::Triangle>& triangles, double step) {
    const Spot from = points[static_cast<std::size_t>(triangles.front().corner[0])];
    const auto row = [](Spread v) { return std::array<double, 3>{v.x, v.y, v.z}; };
    double six = 0;
    Spread sum;
    InertiaTable second{};  // the integrals of x x, x y ...
    for (const hulls::Triangle& t : triangles) {
        std::array<Spread, 4> v;
        for (std::size_t i = 0; i < 3; ++i) {
            v[i] = spread(points[static_cast<std::size_t>(t.corner[i])] - from) * step;
        }
        v[3] = v[0] + v[1] + v[2];
        const double det = dot(v[0], cross(v[1], v[2]));
        six += det, sum = sum + v[3] * det;
        for (const Spread& one : v) {
            const std::array<double, 3> r = row(one);
            for (std::size_t i = 0; i < 3; ++i) {
                for (std::size_t k = 0; k < 3; ++k) {
                    second[i][k] += det * r[i] * r[k] / 120;
                }
            }
        }
    }
    Filled f;
    f.volume = six / 6;
    const Spread middle = sum * (1 / (4 * six));
    const std::array<double, 3> m = row(middle);
    for (std::size_t i = 0; i < 3; ++i) {
        for (std::size_t k = 0; k < 3; ++k) {
            second[i][k] -= f.volume * m[i] * m[k];
        }
    }
    for (std::size_t i = 0; i < 3; ++i) {
        for (std::size_t k = 0; k < 3; ++k) {
            f.inertia[i][k] = (i == k ? second[0][0] + second[1][1] + second[2][2] : 0) - second[i][k];
        }
    }
    f.middle = spread(from) * step + middle;
    return f;
}

double from_line(Spread p, Spread a, Spread b) {
    const Spread way = b - a;
    return length(p - a - way * std::clamp(dot(p - a, way) / dot(way, way), 0.0, 1.0));
}
double from_triangle(Spread p, const std::array<Spread, 3>& c, Spread out) {
    double least = std::numeric_limits<double>::infinity();
    bool over = true;
    for (std::size_t i = 0; i < 3; ++i) {
        const Spread a = c[i], b = c[(i + 1) % 3];
        over = over && dot(cross(b - a, p - a), out) >= 0;
        least = std::min(least, from_line(p, a, b));
    }
    return over ? std::abs(dot(p - c[0], out)) / length(out) : least;
}
// How far the farthest of the points lies outside, in steps of the grid.
double farthest_out(const std::vector<Spot>& points, const std::vector<hulls::Triangle>& triangles) {
    double most = 0;
    for (int p = 0; p < static_cast<int>(points.size()); ++p) {
        // The place of the hull that is nearest to a point outside lies on a triangle that the point sees.
        double least = std::numeric_limits<double>::infinity();
        for (const hulls::Triangle& t : triangles) {
            if (above(points, t, p) > 0) {
                const auto corner = [&](std::size_t i) { return spread(points[static_cast<std::size_t>(t.corner[i])]); };
                least = std::min(least, from_triangle(spread(points[static_cast<std::size_t>(p)]), {corner(0), corner(1), corner(2)}, spread(t.out)));
            }
        }
        most = std::max(most, least < std::numeric_limits<double>::infinity() ? least : 0);
    }
    return most;
}

// A turn as three rows, in double and of length 1 as exactly as that goes.
std::array<Spread, 3> rows_of(Quat turn) {
    const Spread v{static_cast<double>(turn.x), static_cast<double>(turn.y), static_cast<double>(turn.z)};
    const double w = static_cast<double>(turn.w), two = 2 / (dot(v, v) + w * w);
    return {Spread{1 - two * (v.y * v.y + v.z * v.z), two * (v.x * v.y - v.z * w), two * (v.x * v.z + v.y * w)},
            Spread{two * (v.x * v.y + v.z * w), 1 - two * (v.x * v.x + v.z * v.z), two * (v.y * v.z - v.x * w)},
            Spread{two * (v.x * v.z - v.y * w), two * (v.y * v.z + v.x * w), 1 - two * (v.x * v.x + v.y * v.y)}};
}
Vec3 turned_by(const std::array<Spread, 3>& rows, Spread v) { return {static_cast<float>(dot(rows[0], v)), static_cast<float>(dot(rows[1], v)), static_cast<float>(dot(rows[2], v))}; }

}  // namespace

Solid solid_of(const Hull& hull) { return {.shape = Shape::hull, .half = hull.outside(), .hull = &hull}; }

Hull::Hull(std::span<const Vec3> points, int most) {
    if (most < 4 || most > kMostCorners) {
        refuse(std::format("it may have 4 to {} corners, not {}", kMostCorners, most));
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (const Vec3 p = points[i]; !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
            refuse(std::format("number {} is at {} {} {}", i, p.x, p.y, p.z));
        }
    }
    const hulls::Cloud cloud = hulls::cloud_of(points);
    if (cloud.at.size() < 4) {
        refuse(std::format("they are at {} different places, and a solid needs four", cloud.at.size()));
    }
    const hulls::Start start = hulls::start_of(cloud.at);
    const double longest = start.length * cloud.step, thin = kThin * cloud.most;
    if (!(longest >= kShortest && longest <= kLongest)) {
        refuse(std::format("it would be {} m long, and it may be from {} m to {} m", longest, kShortest, kLongest));
    }
    if (start.width * cloud.step < thin) {
        refuse(std::format("they lie on one line, to {} m; so far from their origin it has to be {} m", start.width * cloud.step, thin));
    }
    if (start.height * cloud.step < thin) {
        refuse(std::format("they lie in one plane, to {} m; so far from their origin it has to be {} m", start.height * cloud.step, thin));
    }
    const double flat = kFlat * cloud.most;
    const auto off_of = [&](const hulls::Faceted& h) { return h.corners.empty() ? std::numeric_limits<double>::infinity() : farthest_out(cloud.at, h.triangles) * cloud.step; };
    hulls::Faceted hull = hulls::faceted(cloud.at, start, flat / cloud.step, most);
    double off = off_of(hull);
    // At the edge of a blade a point can lie near both planes and yet far outside. Then only what is nearer to a plane counts as in it, and in the end only what
    // is exactly in it: that loses nothing.
    for (double less = flat / 16; off > kLost * flat && !hull.thinned; less = less > flat / 1000 ? less / 16 : 0) {
        hull = hulls::faceted(cloud.at, start, less / cloud.step, most), off = off_of(hull);
        if (less == 0) {
            break;
        }
    }
    // Some of the corners that it may have can have come to lie in a plane or on an edge, and then others were left out for nothing: so many more are taken.
    constexpr int kMore = 12;
    const auto room = [&] { return most - static_cast<int>(hull.corners.size()); };
    for (int more = 1; more <= kMore && hull.thinned && room() > 0 && off > kLost * flat; ++more) {
        hulls::Faceted fuller = hulls::faceted(cloud.at, start, flat / cloud.step, most + more);
        if (const double by = off_of(fuller); static_cast<int>(fuller.corners.size()) <= most && by < off) {
            hull = std::move(fuller), off = by;
        }
    }
    if (hull.corners.empty()) {
        refuse("as good as all of them lie in one plane");
    }

    const Filled filled = fill(cloud.at, hull.triangles, cloud.step);
    const Together weighs = along_own_axes(filled.volume, {}, filled.inertia);
    const Quat turn = back(weighs.at.turn);
    const std::array<Spread, 3> rows = rows_of(turn);
    volume_ = filled.volume, inertia_ = weighs.weight.heavy;
    if (!std::isnormal(inertia_.x) || !std::isnormal(inertia_.y) || !std::isnormal(inertia_.z)) {
        refuse(std::format("it is so thin that no float holds its inertia, {} {} {} kg m2 for 1 kg/m3", inertia_.x, inertia_.y, inertia_.z));
    }
    lies_ = {turned_by(rows, filled.middle * -1), turn};

    corners_ = static_cast<int>(hull.corners.size()), faces_ = static_cast<int>(hull.faces.size());
    std::vector<std::uint8_t> name(cloud.at.size());  // of each corner, by its number in the cloud
    for (std::size_t i = 0; i < x_.size(); ++i) {
        const int point = hull.corners[i < hull.corners.size() ? i : 0];
        const Vec3 p = turned_by(rows, spread(cloud.at[static_cast<std::size_t>(point)]) * cloud.step - filled.middle);
        x_[i] = p.x, y_[i] = p.y, z_[i] = p.z;
        if (i < hull.corners.size()) {
            name[static_cast<std::size_t>(point)] = static_cast<std::uint8_t>(i);
            outside_ = highest(outside_, {std::abs(p.x), std::abs(p.y), std::abs(p.z)});
            reach_ = std::max(reach_, length(p));
        }
    }
    thinnest_ = std::numeric_limits<float>::infinity();
    for (std::size_t f = 0; f < limit_.size(); ++f) {
        const Vec3 n = turned_by(rows, hull.out[f < hull.out.size() ? f : 0]);
        float high = -std::numeric_limits<float>::infinity(), low = -high;
        for (int i = 0; i < corners_; ++i) {
            high = std::max(high, dot(n, corner(i))), low = std::min(low, dot(n, corner(i)));
        }
        out_x_[f] = n.x, out_y_[f] = n.y, out_z_[f] = n.z, limit_[f] = high;
        thinnest_ = std::min(thinnest_, (high - low) / 2);
    }
    // Whichever of its two faces comes first writes an edge down, and the other finds it. It goes from the lower corner to the higher one.
    std::uint16_t next = 0;
    for (std::size_t f = 0; f < hull.faces.size(); ++f) {
        const std::vector<int>& round = hull.faces[f];
        for (std::size_t i = 0; i < round.size(); ++i) {
            const std::uint8_t a = name[static_cast<std::size_t>(round[i])], b = name[static_cast<std::size_t>(round[(i + 1) % round.size()])];
            const auto known = std::span(edge_).first(at(edges_));
            const auto one = std::ranges::find_if(known, [&](const Edge& e) { return e.from == std::min(a, b) && e.to == std::max(a, b); });
            const int number = static_cast<int>(one - known.begin());
            if (one == known.end()) {
                edge_[at(edges_++)] = {std::min(a, b), std::max(a, b), 0, 0};
            }
            (a < b ? edge_[at(number)].left : edge_[at(number)].right) = static_cast<std::uint8_t>(f);
            round_[next] = a, round_edge_[next] = static_cast<std::uint8_t>(number), ++next;
        }
        from_[f + 1] = next;
    }
    off_ = static_cast<float>(off), thinned_ = hull.thinned;
}

Weight Hull::weight(float density) const { return {static_cast<float>(volume_ * static_cast<double>(density)), inertia_ * density}; }

}  // namespace engine::rigid
