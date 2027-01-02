#include "engine/view/shape.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr float kRound = 2 * std::numbers::pi_v<float>;

// A net of (wide + 1) by (high + 1) corners, bent into a shape. Its columns go anticlockwise as seen from above, its rows downwards.
template <typename CornerAt>
Shape net(int wide, int high, CornerAt corner_at) {
    Shape out;
    for (int row = 0; row <= high; ++row) {
        for (int column = 0; column <= wide; ++column) {
            out.corners.push_back(corner_at(static_cast<float>(column) / static_cast<float>(wide), static_cast<float>(row) / static_cast<float>(high)));
        }
    }
    const auto number = [&](int column, int row) { return static_cast<std::uint32_t>(row * (wide + 1) + column); };
    const auto add = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        const Vec3 one = out.corners[b].at - out.corners[a].at, two = out.corners[c].at - out.corners[a].at, across = cross(one, two);
        if (dot(across, across) > 1e-12F * dot(one, one) * dot(two, two)) {  // at a pole two of the corners are one
            out.triangles.insert(out.triangles.end(), {a, b, c});
        }
    };
    for (int row = 0; row < high; ++row) {
        for (int column = 0; column < wide; ++column) {
            const std::uint32_t a = number(column, row), b = number(column, row + 1), c = number(column + 1, row + 1), d = number(column + 1, row);
            add(a, b, c);
            add(a, c, d);
        }
    }
    return out;
}

}  // namespace

void must_fit(const Shape& shape) {
    if (shape.triangles.size() % 3 != 0 || std::ranges::any_of(shape.triangles, [&](std::uint32_t corner) { return corner >= shape.corners.size(); })) {
        throw std::invalid_argument("a shape has a triangle without its corners");
    }
    for (const ShapeCorner& c : shape.corners) {
        for (const float number : {c.at.x, c.at.y, c.at.z, c.normal.x, c.normal.y, c.normal.z, c.texture[0], c.texture[1], c.along[0], c.along[1], c.along[2], c.along[3]}) {
            if (!std::isfinite(number)) {
                throw std::invalid_argument("a shape has a corner that is nowhere");
            }
        }
    }
    if (!shape.skin.empty() && shape.skin.size() != shape.corners.size()) {
        throw std::invalid_argument("a shape has a skin for other corners than its own");
    }
    if (!shape.extra.empty() && shape.extra.size() != shape.corners.size()) {
        throw std::invalid_argument("a shape has second places on pictures for other corners than its own");
    }
    if (std::ranges::any_of(shape.extra, [](const ShapeExtra& e) { return !std::isfinite(e.texture[0]) || !std::isfinite(e.texture[1]); })) {
        throw std::invalid_argument("a corner of a shape lies nowhere on its second picture");
    }
    for (const SkinCorner& c : shape.skin) {
        if (c.shares[0] + c.shares[1] + c.shares[2] + c.shares[3] != 255) {
            throw std::invalid_argument("a corner of a shape follows its bones more or less than wholly");
        }
    }
}

// Every edge has to be there once each way. Corners count as one if they lie in the same place, for a model has several where its pictures meet; what was worked out
// differs there in the last bits, so a place is a small cube. Two that are one may still lie in two cubes, so other cubes are tried if it seems open.
// Each edge adds a number made of its two ends and takes away that of its way back, so it ends at 0 if all are there. By chance that happens once in 2^64 shapes.
bool is_closed(std::span<const Vec3> places, std::span<const std::uint32_t> triangles) {
    const auto mix = [](std::uint64_t sum) {
        sum = (sum ^ sum >> 30) * 0xbf58476d1ce4e5b9U;
        sum = (sum ^ sum >> 27) * 0x94d049bb133111ebU;
        return sum ^ sum >> 31;
    };
    float most = 0;
    for (const Vec3 at : places) {
        most = std::max({most, std::abs(at.x), std::abs(at.y), std::abs(at.z)});
    }
    if (most <= 0) {
        return false;
    }
    std::vector<std::uint64_t> cubes(places.size());
    return std::ranges::any_of(std::array{0.137F, 0.391F, 0.643F, 0.877F}, [&](float shift) {
        std::ranges::transform(places, cubes.begin(), [&](Vec3 at) {
            std::uint64_t sum = 1;
            for (const float number : {at.x, at.y, at.z}) {
                sum = mix(sum + static_cast<std::uint64_t>(static_cast<std::int64_t>(std::floor(number / most * 2048 + shift))));
            }
            return sum;
        });
        std::uint64_t left = 0;
        bool any = false;
        for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
            const std::array<std::uint64_t, 3> ends{cubes[triangles[i]], cubes[triangles[i + 1]], cubes[triangles[i + 2]]};
            for (std::size_t k = 0; k < 3; ++k) {
                const std::uint64_t a = ends[k], b = ends[(k + 1) % 3];
                left += mix(mix(a) + b) - mix(mix(b) + a);
                any = any || a != b;
            }
        }
        return any && left == 0;
    });
}
bool is_closed(std::span<const ShapeCorner> corners, std::span<const std::uint32_t> triangles) { return is_closed(places_of(corners), triangles); }

std::vector<Vec3> places_of(std::span<const ShapeCorner> corners) {
    std::vector<Vec3> out(corners.size());
    std::ranges::transform(corners, out.begin(), &ShapeCorner::at);
    return out;
}

// Each triangle and the middle of the box make a pyramid; those of sides that look back to the middle count as less than nothing.
float filled(std::span<const Vec3> places, std::span<const std::uint32_t> triangles) {
    if (places.empty()) {
        return 0;
    }
    Vec3 low = places[0], high = low;
    for (const Vec3 at : places) {
        low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
        high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
    }
    const Vec3 middle = (low + high) * 0.5F, size = high - low;
    double sum = 0;
    for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
        sum += static_cast<double>(dot(places[triangles[i]] - middle, cross(places[triangles[i + 1]] - middle, places[triangles[i + 2]] - middle))) / 6;
    }
    const double box = static_cast<double>(size.x) * static_cast<double>(size.y) * static_cast<double>(size.z);
    return box > 0 ? static_cast<float>(sum / box) : 0;
}

Placement sized(const Placement& at, Vec3 size) {
    Placement out = at;
    for (std::size_t row = 0; row < 3; ++row) {
        out.m[4 * row] *= size.x;
        out.m[4 * row + 1] *= size.y;
        out.m[4 * row + 2] *= size.z;
    }
    return out;
}

Shape ball(int parts) {
    if (parts < 4) {
        throw std::invalid_argument("a ball needs four parts or more");
    }
    return net(parts, parts / 2, [](float right, float down) {
        const float round = right * kRound, tilt = down * kRound / 2;
        const Vec3 out{std::sin(tilt) * std::cos(round), std::cos(tilt), -std::sin(tilt) * std::sin(round)};
        return ShapeCorner{.at = out, .normal = out, .texture = {right, down}, .along = {-std::sin(round), 0, -std::cos(round), -1}};
    });
}

Shape capsule(float radius, float half_line, int parts) {
    if (parts < 4 || parts % 4 != 0 || !(radius > 0) || !(half_line >= 0)) {
        throw std::invalid_argument("a capsule needs a multiple of four parts, a radius and a line");
    }
    const int rows = parts / 2 + 1, to_middle = parts / 4;  // a ball's rows, of which the middle one is drawn apart into two
    return net(parts, rows, [&](float right, float down) {
        const int row = static_cast<int>(std::lround(down * static_cast<float>(rows)));
        const bool above = row <= to_middle;
        const float round = right * kRound, tilt = static_cast<float>(above ? row : row - 1) / static_cast<float>(rows - 1) * kRound / 2;
        const Vec3 out{std::sin(tilt) * std::cos(round), std::cos(tilt), -std::sin(tilt) * std::sin(round)};
        return ShapeCorner{.at = out * radius + Vec3{0, above ? half_line : -half_line, 0}, .normal = out, .texture = {right, down}, .along = {-std::sin(round), 0, -std::cos(round), -1}};
    });
}

void add_side(Shape& to, Vec3 low, Vec3 high, Side side) {
    const std::array<float, 3> lows{low.x, low.y, low.z}, highs{high.x, high.y, high.z};
    const auto axis = static_cast<std::size_t>(axis_of(side));
    std::array<float, 3> out{};
    out[axis] = is_positive(side) ? 1.0F : -1.0F;
    const Vec3 normal{out[0], out[1], out[2]};
    // Where a picture's upper edge is: above on the walls, in the north of the upper side and in the south of the lower one.
    const Vec3 up = axis == 1 ? Vec3{0, 0, -normal.y} : Vec3{0, 1, 0}, right = cross(up, normal);
    const auto first = static_cast<std::uint32_t>(to.corners.size());
    for (const auto& [u, v] : {std::pair{0.0F, 0.0F}, {0.0F, 1.0F}, {1.0F, 1.0F}, {1.0F, 0.0F}}) {  // anticlockwise as seen from outside
        const Vec3 way = normal + right * (2 * u - 1) + up * (1 - 2 * v);  // to the corner: each number is 1 or -1, and says which of the two it has
        to.corners.push_back({.at = {way.x > 0 ? highs[0] : lows[0], way.y > 0 ? highs[1] : lows[1], way.z > 0 ? highs[2] : lows[2]}, .normal = normal, .texture = {u, v}, .along = {right.x, right.y, right.z, -1}});
    }
    for (const std::uint32_t k : {0U, 1U, 2U, 0U, 2U, 3U}) {
        to.triangles.push_back(first + k);
    }
}

Shape sharp_box(Vec3 half) {
    for (const float edge : {half.x, half.y, half.z}) {
        if (!(edge > 0) || !std::isfinite(edge)) {
            throw std::invalid_argument("a box needs three edges longer than 0");
        }
    }
    Shape out;
    out.corners.reserve(4 * kSides.size());
    out.triangles.reserve(6 * kSides.size());
    for (const Side side : kSides) {
        add_side(out, half * -1, half, side);
    }
    return out;
}

// A ball cut into eight, drawn apart to the corners of a smaller box: between the pieces lie the flat faces.
Shape rounded_box(Vec3 half, float round, int parts) {
    if (parts < 4 || parts % 4 != 0 || !(round > 0) || !(std::min({half.x, half.y, half.z}) >= round)) {
        throw std::invalid_argument("a rounded box needs a multiple of four parts, and edges at least twice as long as the round is wide");
    }
    const Vec3 in = half - Vec3{round, round, round};
    const int quarter = parts / 4, columns = parts + 4, rows = parts / 2 + 1;  // each quarter has columns of its own, and then comes the first once more
    Shape out = net(columns, rows, [&](float right, float down) {
        const int column = static_cast<int>(std::lround(right * static_cast<float>(columns))), row = static_cast<int>(std::lround(down * static_cast<float>(rows)));
        const int side = column / (quarter + 1), below = row > quarter ? 1 : 0;
        const float turn = static_cast<float>(column - side) / static_cast<float>(parts) * kRound, tilt = static_cast<float>(row - below) / static_cast<float>(rows - 1) * kRound / 2;
        const Vec3 away{std::sin(tilt) * std::cos(turn), std::cos(tilt), -std::sin(tilt) * std::sin(turn)};
        const Vec3 corner{side == 1 || side == 2 ? -in.x : in.x, below == 0 ? in.y : -in.y, side == 2 || side == 3 ? in.z : -in.z};
        return ShapeCorner{.at = corner + away * round, .normal = away, .texture = {right, down}, .along = {-std::sin(turn), 0, -std::cos(turn), -1}};
    });
    for (const float up : {1.0F, -1.0F}) {
        const auto first = static_cast<std::uint32_t>(out.corners.size());
        for (const auto& [x, z] : {std::pair{-1.0F, up}, {1.0F, up}, {1.0F, -up}, {-1.0F, -up}}) {
            out.corners.push_back({.at = {in.x * x, half.y * up, in.z * z}, .normal = {0, up, 0}, .texture = {(1 + x) / 2, (1 + z * up) / 2}, .along = {1, 0, 0, -1}});
        }
        for (const std::uint32_t k : {0U, 1U, 2U, 0U, 2U, 3U}) {
            out.triangles.push_back(first + k);
        }
    }
    return out;
}

Shape timber(Vec3 half, float round, float picture, std::array<float, 2> from) {
    if (!(round > 0) || !(std::min(half.y, half.z) >= round) || !(half.x > 0) || !(picture > 0)) {
        throw std::invalid_argument("a beam has a length, and edges at least twice as long as the round is wide");
    }
    constexpr int kQuarter = 3;  // parts of each round edge
    struct Point {
        Vec3 at, out;
        float way;  // metres round the beam from the first one
    };
    std::vector<Point> rim;  // anticlockwise as seen from where x grows
    for (int side = 0; side < 4; ++side) {
        const Vec3 corner{0, side == 0 || side == 3 ? half.y - round : round - half.y, side < 2 ? half.z - round : round - half.z};
        for (int i = 0; i <= kQuarter; ++i) {
            const float turn = (static_cast<float>(side) + static_cast<float>(i) / kQuarter) * kRound / 4;
            const Vec3 out{0, std::cos(turn), std::sin(turn)}, at = corner + out * round, before = rim.empty() ? at : rim.back().at;
            rim.push_back({at, out, rim.empty() ? 0 : rim.back().way + std::sqrt(dot(at - before, at - before))});
        }
    }
    const Vec3 last = rim.front().at - rim.back().at;
    rim.push_back({rim.front().at, rim.front().out, rim.back().way + std::sqrt(dot(last, last))});
    Shape out;
    for (const Point& p : rim) {
        for (const float x : {-half.x, half.x}) {
            out.corners.push_back({.at = {x, p.at.y, p.at.z}, .normal = p.out, .texture = {from[0] + x / picture, from[1] + p.way / picture}, .along = {1, 0, 0, -1}});
        }
    }
    for (std::uint32_t i = 0; i + 3 < out.corners.size(); i += 2) {
        out.triangles.insert(out.triangles.end(), {i, i + 3, i + 1, i, i + 2, i + 3});
    }
    for (const float end : {-1.0F, 1.0F}) {
        const auto first = static_cast<std::uint32_t>(out.corners.size()), many = static_cast<std::uint32_t>(rim.size() - 1);
        for (std::uint32_t i = 0; i < many; ++i) {
            const Vec3 at = rim[i].at;
            out.corners.push_back({.at = {half.x * end, at.y, at.z}, .normal = {end, 0, 0}, .texture = {from[0] + at.y / picture, from[1] - at.z * end / picture}, .along = {0, 1, 0, -1}});
        }
        for (std::uint32_t i = 1; i + 1 < many; ++i) {
            out.triangles.insert(out.triangles.end(), {first, first + (end > 0 ? i : i + 1), first + (end > 0 ? i + 1 : i)});
        }
    }
    return out;
}

Shape ring(float radius, float thick, int parts, int parts_across) {
    if (parts < 3 || parts_across < 3 || !(thick > 0) || !(radius > thick)) {
        throw std::invalid_argument("such a ring cannot be made");
    }
    return net(parts, parts_across, [&](float right, float down) {
        const float round = right * kRound, tilt = down * kRound;
        const Vec3 away{std::cos(round), 0, -std::sin(round)}, out = away * std::sin(tilt) + Vec3{0, std::cos(tilt), 0};
        return ShapeCorner{.at = away * radius + out * thick, .normal = out, .texture = {right, down}, .along = {-std::sin(round), 0, -std::cos(round), -1}};
    });
}

Shape bent(int parts_round, int parts_down, const std::function<Vec3(float, float)>& at) {
    if (parts_round < 3 || parts_down < 1) {
        throw std::invalid_argument("a bent surface needs three parts round and one down");
    }
    constexpr float kNear = 1e-3F;  // how far to look to each side for the way the surface runs
    const Vec3 seam = at(0, 0.5F) - at(1, 0.5F);
    const bool closed = dot(seam, seam) < 1e-8F;
    const auto apart = [&](float a) { return closed ? a - std::floor(a) : std::clamp(a, 0.0F, 1.0F); };
    Shape out = net(parts_round, parts_down, [&](float round, float down) {
        // At a pole all ways round are one point, so there it looks a little beside it.
        const float level = std::clamp(down, 2 * kNear, 1 - 2 * kNear);
        const Vec3 right = at(apart(round + kNear), level) - at(apart(round - kNear), level), below = at(round, level + kNear) - at(round, level - kNear), away = cross(below, right);
        const Vec3 normal = dot(away, away) > 0 ? unit(away) : Vec3{0, 1, 0}, along = dot(right, right) > 0 ? unit(right) : Vec3{1, 0, 0};
        return ShapeCorner{.at = at(round, down), .normal = normal, .texture = {round, down}, .along = {along.x, along.y, along.z, -1}};
    });
    must_fit(out);
    return out;
}

}  // namespace engine
