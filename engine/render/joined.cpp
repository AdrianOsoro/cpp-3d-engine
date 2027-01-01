#include "engine/render/joined.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <compare>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <tuple>

#include "engine/render/corner_lists.hpp"

namespace engine {

namespace {

struct Found {  // a corner, and a number that is the same for all at its place
    std::uint64_t key;
    std::uint32_t shape, corner;
};

std::uint64_t key_of(Vec3 at) {
    const auto bits = [](float v) { return std::uint64_t{std::bit_cast<std::uint32_t>(v + 0.0F)}; };  // -0 becomes 0
    std::uint64_t key = (bits(at.x) | bits(at.y) << 32) * 0x9e3779b97f4a7c15U;
    key = (key ^ key >> 32 ^ bits(at.z)) * 0xd6e8feb86659fd93U;
    return key ^ key >> 32;
}

// Gives every used corner its point, and returns for each the first one that is the same in everything.
std::vector<std::uint32_t> lay_over(std::span<const Shape* const> shapes, JoinedShapes& out) {
    const std::size_t corners = out.first_corner.back();
    std::vector<std::uint32_t> first(corners, JoinedShapes::kNone);
    std::vector<Found> found;
    found.reserve(corners);
    for (std::uint32_t i = 0; i < shapes.size(); ++i) {
        for (const std::uint32_t corner : shapes[i]->triangles) {
            if (std::uint32_t& own = first[out.first_corner[i] + corner]; own == JoinedShapes::kNone) {
                own = 0;
                found.push_back({key_of(shapes[i]->corners[corner].at), i, corner});
            }
        }
    }
    const auto at = [&](const Found& one) { return shapes[one.shape]->corners[one.corner].at; };
    const auto place = [&](const Found& one) { return std::tuple(at(one).x, at(one).y, at(one).z); };
    const auto rest = [&](const Found& one) {
        const ShapeCorner& c = shapes[one.shape]->corners[one.corner];
        return std::array{c.normal.x, c.normal.y, c.normal.z, c.texture[0], c.texture[1], c.along[0], c.along[1], c.along[2], c.along[3]};
    };
    std::ranges::sort(found, [&](const Found& a, const Found& b) {
        if (a.key != b.key) {
            return a.key < b.key;
        }
        if (const auto order = place(a) <=> place(b); std::is_neq(order)) {
            return std::is_lt(order);
        }
        if (a.shape != b.shape) {
            return a.shape < b.shape;
        }
        if (const auto order = rest(a) <=> rest(b); std::is_neq(order)) {
            return std::is_lt(order);
        }
        return a.corner < b.corner;
    });
    for (std::size_t i = 0; i < found.size(); ++i) {
        const Found& one = found[i];
        const std::uint32_t corner = out.first_corner[one.shape] + one.corner;
        const bool same_place = i > 0 && one.key == found[i - 1].key && place(one) == place(found[i - 1]);
        if (!same_place) {
            out.points.push_back(exact(at(one)));
        }
        out.point_of[corner] = static_cast<std::uint32_t>(out.points.size() - 1);
        const Found& before = found[i > 0 ? i - 1 : 0];
        const bool same = same_place && before.shape == one.shape && same_corner(*shapes[one.shape], one.corner, *shapes[before.shape], before.corner);
        first[corner] = same ? first[out.first_corner[before.shape] + before.corner] : corner;
    }
    // Points that are near each other in the triangles should be so in memory: count them as the triangles come to them.
    std::vector<std::uint32_t> as_used;
    as_used.reserve(corners);
    for (std::uint32_t i = 0; i < shapes.size(); ++i) {
        for (const std::uint32_t corner : shapes[i]->triangles) {
            as_used.push_back(out.point_of[out.first_corner[i] + corner]);
        }
    }
    const std::vector<std::uint32_t> from = in_order_of_use(as_used, out.points.size());
    std::vector<std::uint32_t> to(from.size());
    std::vector<Exact3> points(from.size());
    for (std::uint32_t i = 0; i < from.size(); ++i) {
        to[from[i]] = i, points[i] = out.points[from[i]];
    }
    out.points = std::move(points);
    for (std::uint32_t& point : out.point_of) {
        point = point != JoinedShapes::kNone ? to[point] : point;
    }
    return first;
}

// Where a round thing closes, the last corner often lies a few bits beside the first: sin(2 pi) is not quite 0. Such points are one too, or the two edges would be made
// simpler each by itself, and a crack open between them.
void join_neighbours(JoinedShapes& out) {
    constexpr double kBits = 1.0 / (1 << 21), kCells = 8;  // four steps of a float at the farthest coordinate; and a cell is so many times as wide, so most points ask only their own
    constexpr int kMost = 16;                              // points of one cell that are looked at
    double farthest = 0;
    std::ranges::for_each(out.points, [&](Exact3 at) { farthest = std::max({farthest, std::abs(at.x), std::abs(at.y), std::abs(at.z)}); });
    const double near = farthest * kBits, cell = near * kCells;
    if (!(near > 0)) {
        return;
    }
    const std::size_t places = std::bit_ceil(2 * out.points.size());
    struct Cell {
        std::uint64_t key = UINT64_MAX;
        std::uint32_t first = JoinedShapes::kNone;
    };
    std::vector<Cell> cells(places);
    std::vector<std::uint32_t> next, to;  // the next point in the same cell; and where each goes
    std::vector<Exact3> kept;
    kept.reserve(out.points.size()), next.reserve(out.points.size()), to.reserve(out.points.size());
    const auto key_of_cell = [&](Exact3 at) {
        const auto step = [&](double v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::floor(v / cell)) + (1 << 20)); };  // of 21 bits
        return step(at.x) << 42 | step(at.y) << 21 | step(at.z);
    };
    const auto cell_of = [&](Exact3 where) -> Cell& {
        const std::uint64_t key = key_of_cell(where);
        std::uint64_t at = key * 0x9e3779b97f4a7c15U;
        at ^= at >> 32;
        while (cells[at & (places - 1)].key != key && cells[at & (places - 1)].key != UINT64_MAX) {
            ++at;
        }
        return cells[at & (places - 1)];
    };
    for (const Exact3 at : out.points) {
        std::uint32_t found = JoinedShapes::kNone;
        const auto both = [&](double v) { return std::array{v - near, v + near}; };
        const auto sides = [&](double v) { return std::floor((v - near) / cell) == std::floor((v + near) / cell) ? 1U : 2U; };
        for (std::size_t x = 0; x < sides(at.x) && found == JoinedShapes::kNone; ++x) {
            for (std::size_t y = 0; y < sides(at.y) && found == JoinedShapes::kNone; ++y) {
                for (std::size_t z = 0; z < sides(at.z) && found == JoinedShapes::kNone; ++z) {
                    int looked = 0;
                    for (std::uint32_t one = cell_of({both(at.x)[x], both(at.y)[y], both(at.z)[z]}).first; one != JoinedShapes::kNone && looked < kMost; one = next[one], ++looked) {
                        if (const Exact3 way = kept[one] - at; dot(way, way) <= near * near) {
                            found = one;
                            break;
                        }
                    }
                }
            }
        }
        if (found == JoinedShapes::kNone) {
            found = static_cast<std::uint32_t>(kept.size());
            kept.push_back(at);
            Cell& own = cell_of(at);
            own.key = key_of_cell(at);
            next.push_back(own.first), own.first = found;
        }
        to.push_back(found);
    }
    for (std::uint32_t& point : out.point_of) {
        point = point != JoinedShapes::kNone ? to[point] : point;
    }
    out.points = std::move(kept);
}

void leave_out_doubles(JoinedShapes& out) {
    struct Sorted {
        std::array<std::uint32_t, 3> corners;  // turned so that the lowest is first
        std::uint32_t which;
        auto operator<=>(const Sorted&) const = default;
    };
    const std::size_t count = out.shape_of.size();
    std::vector<Sorted> all(count);
    for (std::size_t i = 0; i < count; ++i) {
        std::array<std::uint32_t, 3> c{out.triangles[3 * i], out.triangles[3 * i + 1], out.triangles[3 * i + 2]};
        std::ranges::rotate(c, std::ranges::min_element(c));
        all[i] = {c, static_cast<std::uint32_t>(i)};
    }
    std::ranges::sort(all);
    std::vector<std::uint8_t> goes(count, 0);
    for (std::size_t i = 1; i < count; ++i) {
        goes[all[i].which] = all[i].corners == all[i - 1].corners ? 1 : 0;
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < count; ++i) {
        if (goes[i] == 0) {
            std::copy_n(out.triangles.begin() + static_cast<std::ptrdiff_t>(3 * i), 3, out.triangles.begin() + static_cast<std::ptrdiff_t>(3 * kept));
            out.shape_of[kept++] = out.shape_of[i];
        }
    }
    out.triangles.resize(3 * kept), out.shape_of.resize(kept);
}

struct Ends {
    Exact3 low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Exact3 high = low * -1;
    void take(Exact3 at) {
        low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
        high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
    }
};

void bring_to_the_middle(JoinedShapes& out) {
    Ends ends;
    std::ranges::for_each(out.points, [&](Exact3 at) { ends.take(at); });
    if (out.points.empty()) {
        return;
    }
    const Exact3 middle = (ends.low + ends.high) * 0.5;
    const double size = length(ends.high - ends.low);
    out.size = size > 0 ? size : 1;
    for (Exact3& at : out.points) {
        at = (at - middle) * (1 / out.size);
    }
}

void find_pieces(JoinedShapes& out) {
    std::vector<std::uint32_t> above(out.points.size());
    std::iota(above.begin(), above.end(), 0U);
    const auto top = [&](std::uint32_t point) {
        while (above[point] != point) {
            point = above[point] = above[above[point]];
        }
        return point;
    };
    for (std::size_t i = 0; i < out.triangles.size(); i += 3) {
        for (std::size_t k = 1; k < 3; ++k) {
            const std::uint32_t a = top(out.point_of[out.triangles[i]]), b = top(out.point_of[out.triangles[i + k]]);
            above[std::max(a, b)] = std::min(a, b);
        }
    }
    out.piece_of.resize(out.points.size());
    std::vector<Ends> ends;
    for (std::uint32_t point = 0; point < out.points.size(); ++point) {
        const std::uint32_t first = top(point);  // never later than the point itself
        if (first == point) {
            out.piece_of[point] = static_cast<std::uint32_t>(ends.size());
            ends.emplace_back();
        } else {
            out.piece_of[point] = out.piece_of[first];
        }
        ends[out.piece_of[point]].take(out.points[point]);
    }
    out.piece_size.reserve(ends.size());
    std::ranges::for_each(ends, [&](const Ends& one) { out.piece_size.push_back(length(one.high - one.low)); });
}

}  // namespace

JoinedShapes joined(std::span<const Shape* const> shapes) {
    JoinedShapes out;
    std::size_t corners = 0, triangles = 0;
    out.first_corner.reserve(shapes.size() + 1);
    out.first_corner.push_back(0);
    for (const Shape* const shape : shapes) {
        must_fit(*shape);
        corners += shape->corners.size(), triangles += shape->triangles.size() / 3;
        if (corners >= JoinedShapes::kNone || triangles > (std::size_t{1} << 30)) {
            throw std::invalid_argument("shapes with too many corners or triangles to make them simpler");
        }
        out.first_corner.push_back(static_cast<std::uint32_t>(corners));
    }
    out.point_of.assign(corners, JoinedShapes::kNone);
    const std::vector<std::uint32_t> first = lay_over(shapes, out);
    join_neighbours(out);
    out.triangles.reserve(3 * triangles), out.shape_of.reserve(triangles);
    for (std::uint32_t i = 0; i < shapes.size(); ++i) {
        const std::vector<std::uint32_t>& own = shapes[i]->triangles;
        for (std::size_t t = 0; t < own.size(); t += 3) {
            const std::uint32_t a = first[out.first_corner[i] + own[t]], b = first[out.first_corner[i] + own[t + 1]], c = first[out.first_corner[i] + own[t + 2]];
            if (out.point_of[a] != out.point_of[b] && out.point_of[b] != out.point_of[c] && out.point_of[c] != out.point_of[a]) {
                out.triangles.insert(out.triangles.end(), {a, b, c});
                out.shape_of.push_back(i);
            }
        }
    }
    leave_out_doubles(out);
    bring_to_the_middle(out);
    find_pieces(out);
    return out;
}

}  // namespace engine
