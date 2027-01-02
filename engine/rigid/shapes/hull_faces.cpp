// Merging faces that are almost one is the known cure for hulls that tremble: a box whose corners were rounded has twelve triangles, each leaning another way, and
// what lies on it would be pushed along another one in each step (Gregorius, "Implementing QuickHull", GDC 2014). Most programs merge
// while the hull grows, and then have to mend what that tears. Here the hull is whole from the beginning, as it is made of whole numbers; faces are merged
// afterwards, and a corner that turns out to be none is taken from the points and the hull made anew. So every hull that comes out was checked as a whole.
#include "engine/rigid/shapes/hull_faces.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace engine::rigid::hulls {

namespace {

std::size_t at(int i) { return static_cast<std::size_t>(i); }

// Which face each triangle belongs to. The largest triangles begin, since their planes are known best.
std::vector<int> merge(std::span<const Spot> points, const std::vector<Triangle>& triangles, double flat) {
    std::vector<double> size;
    size.reserve(triangles.size());
    for (const Triangle& t : triangles) {
        size.push_back(length(spread(t.out)));
    }
    std::vector<int> order(triangles.size()), face(triangles.size(), -1), now;
    std::iota(order.begin(), order.end(), 0);
    std::ranges::sort(order, [&](int a, int b) { return size[at(a)] > size[at(b)] || (size[at(a)] == size[at(b)] && a < b); });
    int count = 0;
    for (const int first : order) {
        if (face[at(first)] >= 0) {
            continue;
        }
        const Triangle& plane = triangles[at(first)];
        now.assign(1, first), face[at(first)] = count;
        while (!now.empty()) {
            const Triangle& t = triangles[at(now.back())];
            now.pop_back();
            for (const int b : t.beside) {
                const Triangle& next = triangles[at(b)];
                if (face[at(b)] < 0 && dot(spread(plane.out), spread(next.out)) > 0 &&
                    std::ranges::all_of(next.corner, [&](int c) { return std::abs(above(points, plane, c)) <= flat; })) {
                    face[at(b)] = count;
                    now.push_back(b);
                }
            }
        }
        ++count;
    }
    return face;
}

struct Looked {
    std::vector<int> none;  // corners that are none
    bool tangled = false;   // the faces do not fit together
    Faceted hull;
};

// The corners of one face in their order, from its lowest one on. Empty if its rim is not a single round.
std::vector<int> round_of(const std::vector<std::pair<int, int>>& rim) {
    std::vector<int> round;
    int now = std::ranges::min_element(rim)->first;
    for (std::size_t i = 0; i < rim.size(); ++i) {
        round.push_back(now);
        const auto next = std::ranges::find(rim, now, &std::pair<int, int>::first);
        if (next == rim.end() || std::ranges::count(rim, now, &std::pair<int, int>::first) != 1) {
            return {};
        }
        now = next->second;
        if (now == round.front() && i + 1 < rim.size()) {
            return {};
        }
    }
    return now == round.front() ? round : std::vector<int>{};
}

Looked look(std::span<const Spot> points, std::vector<Triangle> triangles, double flat) {
    Looked l;
    const std::vector<int> face = merge(points, triangles, flat);
    const int faces = 1 + *std::ranges::max_element(face);
    std::vector<int> begins(points.size(), -1);  // a triangle at each corner
    for (int i = 0; i < static_cast<int>(triangles.size()); ++i) {
        for (const int c : triangles[at(i)].corner) {
            begins[at(c)] = i;
        }
    }
    std::vector<char> beside_none(points.size(), 0);  // of two neighbours only one goes at a time: the other may be needed then
    std::vector<int> met, around;
    const auto take_out = [&](int corner) {
        const auto place = [&](const Triangle& t) { return at(static_cast<int>(std::ranges::find(t.corner, corner) - t.corner.begin())); };
        around.clear();
        for (int i = begins[at(corner)]; around.empty() || i != begins[at(corner)]; i = triangles[at(i)].beside[place(triangles[at(i)])]) {
            around.push_back(triangles[at(i)].corner[(place(triangles[at(i)]) + 1) % 3]);
        }
        if (beside_none[at(corner)] == 0) {
            l.none.push_back(corner);
            std::ranges::for_each(around, [&](int c) { beside_none[at(c)] = 1; });
        }
    };
    for (int corner = 0; corner < static_cast<int>(points.size()); ++corner) {
        if (begins[at(corner)] < 0) {
            continue;
        }
        l.hull.corners.push_back(corner);
        met.clear();
        int changes = 0;
        for (int i = begins[at(corner)], first = i; met.empty() || i != first;) {
            const Triangle& t = triangles[at(i)];
            const int next = t.beside[at(static_cast<int>(std::ranges::find(t.corner, corner) - t.corner.begin()))];
            changes += face[at(i)] != face[at(next)] ? 1 : 0;
            met.push_back(face[at(i)]);
            i = next;
        }
        std::ranges::sort(met);
        const int different = static_cast<int>(met.size() - std::ranges::unique(met).size());
        if (different < 3) {
            take_out(corner);
        } else if (changes != different) {
            l.tangled = true;
        }
    }
    if (!l.none.empty() || l.tangled) {
        return l;
    }
    std::vector<std::vector<std::pair<int, int>>> rims(at(faces));
    std::vector<std::pair<int, int>> shared;
    l.hull.out.resize(at(faces));
    for (std::size_t i = 0; i < triangles.size(); ++i) {
        const Triangle& t = triangles[i];
        Spread& out = l.hull.out[at(face[i])];
        out = out + spread(t.out);
        for (std::size_t k = 0; k < 3; ++k) {
            if (const int other = face[at(t.beside[k])]; other != face[i]) {
                rims[at(face[i])].emplace_back(t.corner[k], t.corner[(k + 1) % 3]);
                shared.emplace_back(face[i], other);
            }
        }
    }
    // A corner that dents its face lies a hair inside what the others make.
    for (std::size_t f = 0; f < rims.size(); ++f) {
        l.hull.out[f] = l.hull.out[f] * (1 / length(l.hull.out[f]));
        l.hull.faces.push_back(round_of(rims[f]));
        const std::vector<int>& round = l.hull.faces.back();
        l.tangled |= round.size() < 3;
        for (std::size_t i = 0; i < round.size(); ++i) {
            const int before = round[i], here = round[(i + 1) % round.size()], after = round[(i + 2) % round.size()];
            if (dot(spread(cross(points[at(here)] - points[at(before)], points[at(after)] - points[at(here)])), l.hull.out[f]) < 0 && !std::ranges::contains(l.none, here)) {
                take_out(here);
            }
        }
    }
    std::ranges::sort(shared);  // two faces have at most one edge in common,
    const std::size_t edges = shared.size() / 2;
    l.tangled |= std::ranges::adjacent_find(shared) != shared.end();
    l.tangled |= l.hull.corners.size() + l.hull.faces.size() != edges + 2;  // and Euler's sum holds
    l.hull.triangles = std::move(triangles);
    return l;
}

}  // namespace

Faceted faceted(std::span<const Spot> points, const Start& start, double flat, int most) {
    Grown grown = grow(points, start, flat, most);
    const bool thinned = grown.stopped;
    std::vector<int> name(points.size());  // of those points that are still looked at, their numbers in the cloud
    std::iota(name.begin(), name.end(), 0);
    std::vector<Spot> left(points.begin(), points.end());
    for (;;) {
        Looked l = look(left, std::move(grown.triangles), flat);
        if (l.none.empty() && !l.tangled) {
            for (Triangle& t : l.hull.triangles) {
                std::ranges::for_each(t.corner, [&](int& c) { c = name[at(c)]; });
            }
            std::ranges::for_each(l.hull.corners, [&](int& c) { c = name[at(c)]; });
            for (std::vector<int>& face : l.hull.faces) {
                std::ranges::for_each(face, [&](int& c) { c = name[at(c)]; });
            }
            l.hull.thinned = thinned;
            return std::move(l.hull);
        }
        if (l.none.empty()) {
            if (flat == 0) {
                throw std::invalid_argument("no hull with faces comes out of these points");
            }
            flat = 0;  // only what is exactly in one plane is one face then, and that always fits together
        }
        std::vector<int> names;
        std::vector<Spot> fewer;
        for (const int c : l.hull.corners) {
            if (!std::ranges::contains(l.none, c)) {
                names.push_back(name[at(c)]), fewer.push_back(left[at(c)]);
            }
        }
        name = std::move(names), left = std::move(fewer);
        const Start again = start_of(left);
        if (again.height == 0) {
            throw std::invalid_argument("the points of a hull lie all in one plane");
        }
        grown = grow(left, again, 0, static_cast<int>(left.size()) + 1);
    }
}

}  // namespace engine::rigid::hulls
