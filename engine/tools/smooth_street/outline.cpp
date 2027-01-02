#include "engine/tools/smooth_street/outline.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace street {

namespace {

// Twice the area of a triangle; above 0 if it goes round as an outline does.
double turn(Point a, Point b, Point c) { return (b.z - a.z) * (c.x - a.x) - (b.x - a.x) * (c.z - a.z); }

bool covers(Point a, Point b, Point c, Point p) { return turn(a, b, p) >= 0 && turn(b, c, p) >= 0 && turn(c, a, p) >= 0; }

using Numbers = std::vector<std::uint32_t>;

// Ties a hole to the ring round it by a cut there and back, from its easternmost point to a corner that it sees.
void tie(Numbers& ring, Numbers hole, std::span<const Point> points) {
    std::ranges::rotate(hole, std::ranges::max_element(hole, {}, [&](std::uint32_t i) { return points[i].x; }));
    const Point from = points[hole.front()];
    const auto crosses = [&](Point to) {
        for (std::size_t i = 0; i < ring.size(); ++i) {
            const Point a = points[ring[i]], b = points[ring[(i + 1) % ring.size()]];
            if (a == to || b == to) {
                continue;
            }
            if (turn(from, to, a) * turn(from, to, b) < 0 && turn(a, b, from) * turn(a, b, to) < 0) {
                return true;
            }
        }
        return false;
    };
    std::size_t best = 0;
    double nearest = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const double away = length(points[ring[i]] - from);
        if (away < nearest && !crosses(points[ring[i]])) {
            nearest = away, best = i;
        }
    }
    hole.push_back(hole.front());
    hole.push_back(ring[best]);
    ring.insert(ring.begin() + static_cast<std::ptrdiff_t>(best) + 1, hole.begin(), hole.end());
}

}  // namespace

// Not hypot, which is ten times as slow: it guards against numbers that no map has.
double length(Point a) { return std::sqrt(a.x * a.x + a.z * a.z); }
Point unit(Point a) { return a * (1 / length(a)); }

double area_of(std::span<const Point> outline) {
    double twice = 0;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const Point a = outline[i], b = outline[(i + 1) % outline.size()];
        twice += b.x * a.z - a.x * b.z;
    }
    return twice / 2;
}

Line tidy(Line outline, double nearer) {
    bool changed = true;
    while (changed && outline.size() >= 3) {
        changed = false;
        for (std::size_t i = 0; i < outline.size() && outline.size() >= 3; ++i) {
            const Point before = outline[(i + outline.size() - 1) % outline.size()], here = outline[i], after = outline[(i + 1) % outline.size()];
            const double across = length(after - before);
            const bool same = length(here - before) < nearer;
            const bool straight = across < nearer || (std::abs(turn(before, here, after)) / across < nearer / 3 && dot(here - before, after - here) > 0);
            if (same || straight) {
                outline.erase(outline.begin() + static_cast<std::ptrdiff_t>(i));
                changed = true;
                --i;
            }
        }
    }
    if (outline.size() < 3 || std::abs(area_of(outline)) < nearer) {
        return {};
    }
    if (area_of(outline) < 0) {
        std::ranges::reverse(outline);
    }
    return outline;
}

bool is_in(std::span<const Point> outline, Point at) {
    bool in = false;
    for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
        const Point a = outline[i], b = outline[j];
        if ((a.z > at.z) != (b.z > at.z) && at.x < (b.x - a.x) * (at.z - a.z) / (b.z - a.z) + a.x) {
            in = !in;
        }
    }
    return in;
}

double distance_to_line(std::span<const Point> line, bool closed, Point at) {
    double best = std::numeric_limits<double>::max();
    const std::size_t pieces = line.size() - (closed ? 0 : 1);
    for (std::size_t i = 0; i < pieces; ++i) {
        const Point a = line[i], along = line[(i + 1) % line.size()] - a;
        const double square = dot(along, along), t = square > 0 ? std::clamp(dot(at - a, along) / square, 0.0, 1.0) : 0;
        const Point away = at - a - along * t;
        best = std::min(best, dot(away, away));
    }
    return std::sqrt(best);
}

double signed_distance(std::span<const Point> outline, Point at) {
    const double away = distance_to_line(outline, true, at);
    return is_in(outline, at) ? -away : away;
}

Point middle_of(std::span<const Point> outline) {
    Point sum;
    double twice = 0;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const Point a = outline[i] - outline[0], b = outline[(i + 1) % outline.size()] - outline[0];
        const double part = b.x * a.z - a.x * b.z;
        sum = sum + (a + b) * part;
        twice += part;
    }
    return twice == 0 ? outline[0] : outline[0] + sum * (1 / (3 * twice));
}

std::vector<std::array<std::uint32_t, 3>> triangles_of(std::span<const Point> outline, std::span<const Line> holes) {
    std::vector<Point> points(outline.begin(), outline.end());
    Numbers ring(points.size());
    std::iota(ring.begin(), ring.end(), 0U);
    std::vector<Numbers> inner;
    for (const Line& hole : holes) {
        Numbers numbers(hole.size());
        std::iota(numbers.begin(), numbers.end(), static_cast<std::uint32_t>(points.size()));
        if (area_of(hole) > 0) {
            std::ranges::reverse(numbers);
        }
        points.insert(points.end(), hole.begin(), hole.end());
        inner.push_back(std::move(numbers));
    }
    // The easternmost first: it sees the outline, and each after it sees that or one before.
    std::ranges::stable_sort(inner, std::greater<>{}, [&](const Numbers& numbers) { return points[*std::ranges::max_element(numbers, {}, [&](std::uint32_t i) { return points[i].x; })].x; });
    for (Numbers& hole : inner) {
        tie(ring, std::move(hole), points);
    }
    std::vector<std::array<std::uint32_t, 3>> out;
    while (ring.size() > 3) {
        // Of all corners that can be cut off, the one that leaves the least thin triangle.
        std::size_t best = ring.size();
        double widest = 0;
        for (std::size_t i = 0; i < ring.size(); ++i) {
            const std::uint32_t before = ring[(i + ring.size() - 1) % ring.size()], here = ring[i], after = ring[(i + 1) % ring.size()];
            const Point a = points[before], b = points[here], c = points[after];
            const double twice = turn(a, b, c), longest = std::max({length(b - a), length(c - b), length(a - c)});
            if (!(twice > 1e-7) || twice / (longest * longest) <= widest) {
                continue;
            }
            const bool free = std::ranges::none_of(ring, [&](std::uint32_t i2) { return points[i2] != a && points[i2] != b && points[i2] != c && covers(a, b, c, points[i2]); });
            if (free) {
                best = i, widest = twice / (longest * longest);
            }
        }
        if (best == ring.size()) {
            return {};
        }
        out.push_back({ring[(best + ring.size() - 1) % ring.size()], ring[best], ring[(best + 1) % ring.size()]});
        ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(best));
        // A cut there and back may leave points that lie on each other or in line: such a corner has no surface.
        for (std::size_t i = 0; i < ring.size() && ring.size() > 3; ++i) {
            const Point a = points[ring[(i + ring.size() - 1) % ring.size()]], b = points[ring[i]], c = points[ring[(i + 1) % ring.size()]];
            if (a == b || (a == c && std::abs(turn(a, b, c)) < 1e-9)) {
                ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(i));
                --i;
            }
        }
    }
    if (ring.size() == 3 && turn(points[ring[0]], points[ring[1]], points[ring[2]]) > 1e-7) {
        out.push_back({ring[0], ring[1], ring[2]});
    }
    return out;
}

}  // namespace street
