#include "engine/rigid/touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace engine::rigid {

namespace {

float& part(Vec3& v, std::size_t i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
float part(const Vec3& v, std::size_t i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

struct Box {
    Vec3 middle;  // counted from a's middle
    std::array<Vec3, 3> axis;
    Vec3 half;
    std::uint8_t covered;
};

Box box_of(const Solid& s, Quat turn, Vec3 middle) { return {middle, flipped(matrix(turn)).row, s.half, s.covered}; }

// Would `out`, which leads out of the box, lead through a covered face?
bool through_covered(const Box& box, Vec3 out) {
    constexpr float kLevel = 0.01f;
    for (std::size_t i = 0; box.covered != 0 && i < 3; ++i) {
        const float along = dot(box.axis[i], out);
        const int face = (along > 0 ? 1 : 2) << (2 * i);
        if (std::abs(along) > kLevel && (box.covered & face) != 0) {
            return true;
        }
    }
    return false;
}

struct Corner {
    Vec3 at;
    std::uint8_t in = 0, out = 0;  // the two lines that meet in it: 0..3 edges of its own face, 4..7 sides of the other box
};
struct Outline {
    std::array<Corner, 8> corner;
    int count = 0;
};

// Keeps what lies behind the plane dot(normal, p) = limit (Sutherland and Hodgman, 1974).
Outline cut(const Outline& from, Vec3 normal, float limit, std::uint8_t line) {
    Outline to;
    for (int i = 0; i < from.count; ++i) {
        const Corner& a = from.corner[static_cast<std::size_t>(i)];
        const Corner& b = from.corner[static_cast<std::size_t>((i + 1) % from.count)];
        const float over_a = dot(normal, a.at) - limit, over_b = dot(normal, b.at) - limit;
        if (over_a <= 0 && to.count < 8) {
            to.corner[static_cast<std::size_t>(to.count++)] = a;
        }
        if ((over_a <= 0) != (over_b <= 0) && to.count < 8) {
            const Vec3 at = a.at + (b.at - a.at) * (over_a / (over_a - over_b));
            to.corner[static_cast<std::size_t>(to.count++)] = over_a <= 0 ? Corner{at, a.out, line} : Corner{at, line, a.out};
        }
    }
    return to;
}

// Four points carry as well as eight: the deepest, the one farthest from it, and the farthest to each side of the line between.
void keep_four(std::array<TouchPoint, 8>& p, int& count, Vec3 away) {
    if (count <= 4) {
        return;
    }
    const auto best = [&](int from, auto&& worth) {
        int at = from;
        float most = -std::numeric_limits<float>::infinity();
        for (int i = from; i < count; ++i) {
            if (const float w = worth(p[static_cast<std::size_t>(i)]); w > most) {
                most = w, at = i;
            }
        }
        std::swap(p[static_cast<std::size_t>(from)], p[static_cast<std::size_t>(at)]);
    };
    best(0, [](const TouchPoint& t) { return -t.gap; });
    best(1, [&](const TouchPoint& t) { const Vec3 d = t.on_a - p[0].on_a; return dot(d, d); });
    const Vec3 side = cross(p[1].on_a - p[0].on_a, away);
    best(2, [&](const TouchPoint& t) { return dot(t.on_a - p[0].on_a, side); });
    best(3, [&](const TouchPoint& t) { return -dot(t.on_a - p[0].on_a, side); });
    count = 4;
}

// `flat` gives the plane, with its face `i` that looks along `out`; the nearest face of the other box is cut to its outline.
void face_points(const Box& flat, std::size_t i, Vec3 out, const Box& other, bool flat_is_b, Vec3 offset, float reach, Touch& result) {
    std::size_t k = 0;
    float most = -1;
    for (std::size_t j = 0; j < 3; ++j) {
        if (const float along = std::abs(dot(other.axis[j], out)); along > most) {
            most = along, k = j;
        }
    }
    const float to = dot(other.axis[k], out) > 0 ? -1.0f : 1.0f;
    const std::size_t u = (k + 1) % 3, v = (k + 2) % 3;
    const Vec3 middle = other.middle + other.axis[k] * (to * part(other.half, k));
    const Vec3 du = other.axis[u] * part(other.half, u), dv = other.axis[v] * part(other.half, v);
    Outline outline;
    outline.count = 4;
    outline.corner[0] = {middle + du + dv, 3, 0};
    outline.corner[1] = {middle - du + dv, 0, 1};
    outline.corner[2] = {middle - du - dv, 1, 2};
    outline.corner[3] = {middle + du - dv, 2, 3};
    std::uint8_t line = 4;
    for (std::size_t j = 0; j < 3; ++j) {
        if (j != i) {
            const float at = dot(flat.axis[j], flat.middle), wide = part(flat.half, j);
            outline = cut(outline, flat.axis[j], at + wide, line++);
            outline = cut(outline, Vec3{} - flat.axis[j], wide - at, line++);
        }
    }
    const float level = dot(out, flat.middle) + part(flat.half, i);
    std::array<TouchPoint, 8> found;
    int count = 0;
    for (int c = 0; c < outline.count; ++c) {
        const Corner& corner = outline.corner[static_cast<std::size_t>(c)];
        const float gap = dot(out, corner.at) - level;
        if (gap <= reach) {
            const Vec3 at = corner.at - out * (gap / 2);  // halfway between the two surfaces
            const auto face = static_cast<std::uint32_t>(i * 2 + (flat_is_b ? 1 : 0)), others = static_cast<std::uint32_t>(k * 2 + (to > 0 ? 1 : 0));
            found[static_cast<std::size_t>(count++)] = {at, at - offset, gap, face << 16 | others << 12 | static_cast<std::uint32_t>(corner.in) << 4 | corner.out};
        }
    }
    keep_four(found, count, out);
    result.count = count;
    std::copy_n(found.begin(), count, result.point.begin());
}

Touch box_box(const Solid& sa, Quat turn_a, const Solid& sb, Quat turn_b, Vec3 offset, float reach) {
    const Box a = box_of(sa, turn_a, {}), b = box_of(sb, turn_b, offset);
    std::array<std::array<float, 3>, 3> r, wide;  // how the axes of a and b lie to each other
    for (std::size_t i = 0; i < 3; ++i) {
        for (std::size_t j = 0; j < 3; ++j) {
            r[i][j] = dot(a.axis[i], b.axis[j]);
            wide[i][j] = std::abs(r[i][j]);
        }
    }
    // Two boxes are apart if and only if one of 15 directions has a gap: the faces of both, and each edge of one across each of the
    // other ("separating axes", Gottschalk 1996). If none has, the least overlap says which way is out.
    constexpr float kNone = -std::numeric_limits<float>::infinity();
    float best_face = kNone, best_edge = kNone;
    std::size_t face = 0, edge_a = 0, edge_b = 0;
    Vec3 face_out, edge_out;
    bool apart = false;
    const auto allowed = [&](Vec3 away) { return !through_covered(a, away) && !through_covered(b, Vec3{} - away); };
    const auto try_face = [&](std::size_t number, Vec3 axis, float gap) {
        const Vec3 away = dot(axis, offset) < 0 ? Vec3{} - axis : axis;
        const bool may = allowed(away);
        // Beside a covered face and not yet over it: the neighbour that covers it is responsible.
        apart = apart || gap > reach || (gap > 0 && !may);
        constexpr float kStay = 0.001f;  // of two that are as good, the first, or it would change from step to step
        if (may && gap > best_face + kStay) {
            best_face = gap, face = number, face_out = away;
        }
    };
    for (std::size_t i = 0; i < 3; ++i) {
        try_face(i, a.axis[i], std::abs(dot(a.axis[i], offset)) - part(a.half, i) - (b.half.x * wide[i][0] + b.half.y * wide[i][1] + b.half.z * wide[i][2]));
    }
    for (std::size_t j = 0; j < 3; ++j) {
        try_face(3 + j, b.axis[j], std::abs(dot(b.axis[j], offset)) - part(b.half, j) - (a.half.x * wide[0][j] + a.half.y * wide[1][j] + a.half.z * wide[2][j]));
    }
    for (std::size_t i = 0; i < 3 && !apart; ++i) {
        for (std::size_t j = 0; j < 3 && !apart; ++j) {
            const float long_squared = 1 - r[i][j] * r[i][j];
            if (long_squared < 1e-4f) {
                continue;  // side by side: the faces say it all
            }
            Vec3 axis = cross(a.axis[i], b.axis[j]) * (1 / std::sqrt(long_squared));
            axis = dot(axis, offset) < 0 ? Vec3{} - axis : axis;
            float gap = dot(axis, offset);
            for (std::size_t k = 0; k < 3; ++k) {
                gap -= part(a.half, k) * std::abs(dot(a.axis[k], axis)) + part(b.half, k) * std::abs(dot(b.axis[k], axis));
            }
            const bool may = allowed(axis);
            apart = gap > reach || (gap > 0 && !may);
            if (may && gap > best_edge) {
                best_edge = gap, edge_a = i, edge_b = j, edge_out = axis;
            }
        }
    }
    Touch result;
    if (apart || (best_face == kNone && best_edge == kNone)) {
        return result;
    }
    constexpr float kFaceIsBetter = 0.004f;  // a face gives up to four points and rests quietly, an edge gives one
    if (best_edge > best_face + kFaceIsBetter) {
        // The two edges that meet, and the points on them that are nearest to each other.
        Vec3 on_a, on_b = offset;
        for (std::size_t k = 0; k < 3; ++k) {
            if (k != edge_a) {
                on_a = on_a + a.axis[k] * (dot(a.axis[k], edge_out) > 0 ? part(a.half, k) : -part(a.half, k));
            }
            if (k != edge_b) {
                on_b = on_b + b.axis[k] * (dot(b.axis[k], edge_out) > 0 ? -part(b.half, k) : part(b.half, k));
            }
        }
        const Vec3 ea = a.axis[edge_a], eb = b.axis[edge_b], between = on_b - on_a;
        const float along = r[edge_a][edge_b], by = 1 / (1 - along * along), da = dot(ea, between), db = dot(eb, between);
        const float ha = part(a.half, edge_a), hb = part(b.half, edge_b);
        const Vec3 pa = on_a + ea * std::clamp((da - along * db) * by, -ha, ha), pb = on_b + eb * std::clamp((along * da - db) * by, -hb, hb);
        const Vec3 at = (pa + pb) * 0.5f;
        result.away = edge_out;
        result.count = 1;
        result.point[0] = {at, at - offset, best_edge, static_cast<std::uint32_t>(1u << 20 | edge_a << 4 | edge_b)};
        return result;
    }
    result.away = face_out;
    if (face < 3) {
        face_points(a, face, face_out, b, false, offset, reach, result);
    } else {
        face_points(b, face - 3, Vec3{} - face_out, a, true, offset, reach, result);
    }
    return result;
}

Touch ball_ball(const Solid& a, const Solid& b, Vec3 offset, float reach) {
    Touch result;
    const float far = std::sqrt(dot(offset, offset)), gap = far - a.half.x - b.half.x;
    if (gap > reach) {
        return result;
    }
    result.away = far > 1e-6f ? offset * (1 / far) : Vec3{0, 1, 0};
    result.count = 1;
    const Vec3 at = result.away * (a.half.x + gap / 2);
    result.point[0] = {at, at - offset, gap, 0};
    return result;
}

Touch box_ball(const Solid& box, Quat turn, const Solid& ball, Vec3 offset, float reach) {
    Touch result;
    const Vec3 in = turned(back(turn), offset);  // the ball's middle as the box sees it
    const Vec3 near{std::clamp(in.x, -box.half.x, box.half.x), std::clamp(in.y, -box.half.y, box.half.y), std::clamp(in.z, -box.half.z, box.half.z)};
    Vec3 out = in - near;
    float far = std::sqrt(dot(out, out));
    if (far > 1e-6f) {
        out = out * (1 / far);
    } else {  // its middle is inside: out through the nearest face that is free
        float least = std::numeric_limits<float>::infinity();
        for (std::size_t i = 0; i < 3; ++i) {
            const float to = part(in, i) < 0 ? -1.0f : 1.0f, deep = part(box.half, i) - std::abs(part(in, i));
            if (const int name = (to > 0 ? 1 : 2) << (2 * i); deep < least && (box.covered & name) == 0) {
                least = deep;
                out = {};
                part(out, i) = to;
            }
        }
        if (least == std::numeric_limits<float>::infinity()) {
            return result;
        }
        far = -least;
    }
    const float gap = far - ball.half.x;
    const Vec3 away = turned(turn, out);
    if (gap > reach || through_covered(box_of(box, turn, {}), away)) {
        return result;
    }
    result.away = away;
    result.count = 1;
    const Vec3 at = offset - away * (ball.half.x + gap / 2);
    result.point[0] = {at, at - offset, gap, 0};
    return result;
}

}  // namespace

Touch touch(const Solid& a, Quat turn_a, const Solid& b, Quat turn_b, Vec3 offset, float reach) {
    if (a.shape == Shape::box && b.shape == Shape::box) {
        return box_box(a, turn_a, b, turn_b, offset, reach);
    }
    if (a.shape == Shape::ball && b.shape == Shape::ball) {
        return ball_ball(a, b, offset, reach);
    }
    if (a.shape == Shape::box) {
        return box_ball(a, turn_a, b, offset, reach);
    }
    Touch t = box_ball(b, turn_b, a, Vec3{} - offset, reach);
    t.away = Vec3{} - t.away;
    std::swap(t.point[0].on_a, t.point[0].on_b);
    return t;
}

}  // namespace engine::rigid
