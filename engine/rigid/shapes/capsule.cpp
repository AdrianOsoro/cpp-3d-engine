#include "engine/rigid/shapes/capsule.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

#include "engine/rigid/shapes/outline.hpp"

namespace engine::rigid {

namespace {

constexpr float kNothing = 1e-6f;     // metres: no direction can be told from less. These lengths are for bodies of a metre, see Fine
constexpr float kCrosses = 1e-3f;     // metres: two lines so near cross each other, and lead apart across both
constexpr float kNearer = 5e-4f;      // metres
constexpr float kLiesFlat = 0.9999f;  // cosine: so nearly along a face, both ends of the line carry

Touch ball_capsule(const Solid& ball, Vec3 line, float skin, Vec3 offset, float reach, Fine fine) {
    Touch result;
    const float long_squared = dot(line, line), on = long_squared > 0 ? std::clamp(-dot(offset, line) / long_squared, -1.0f, 1.0f) : 0;
    const Vec3 to = offset + line * on;
    const float far = std::sqrt(dot(to, to)), gap = far - ball.half.x - skin;
    if (gap > reach) {
        return result;
    }
    result.away = far > kNothing * fine.by ? to * (1 / far) : Vec3{0, 1, 0};
    result.count = 1;
    const Vec3 at = result.away * (ball.half.x + gap / 2);
    result.point[0] = {at, at - offset, gap, 0};
    return result;
}

Touch capsule_capsule(Vec3 first, float first_skin, Vec3 second, float second_skin, Vec3 offset, float reach, Fine fine) {
    Touch result;
    const Nearest n = nearest_of_lines(first, second, offset);
    const float far = std::sqrt(dot(n.between, n.between));
    if (far - first_skin - second_skin > reach) {
        return result;
    }
    result.away = far > kNothing * fine.by ? n.between * (1 / far) : Vec3{0, 1, 0};
    if (const Vec3 crossing = cross(first, second); far < fine.of(kCrosses) && dot(crossing, crossing) > kNothing * (fine.by * fine.by) * (fine.by * fine.by)) {
        result.away = unit(crossing) * (dot(crossing, offset) < 0 ? -1.0f : 1.0f);
    }
    const auto put = [&](float on_first, float on_second, std::uint32_t name) {
        const Vec3 from = first * on_first, to = offset + second * on_second;
        const float gap = dot(to - from, result.away) - first_skin - second_skin;
        if (gap <= reach) {
            const Vec3 at = from + result.away * (first_skin + gap / 2);
            result.point[static_cast<std::size_t>(result.count++)] = {at, at - offset, gap, name};
        }
    };
    const float ff = dot(first, first), ss = dot(second, second), fs = dot(first, second);
    if (ff > 0 && ss > 0 && fs * fs > kLiesFlat * kLiesFlat * ff * ss) {  // side by side: they touch along the part that they share
        const float a = (dot(offset, first) - std::abs(fs)) / ff, b = (dot(offset, first) + std::abs(fs)) / ff;  // the second one's ends, on the first
        const float from = std::max(-1.0f, a), to = std::min(1.0f, b);
        if (to - from > 0.01f) {
            const auto on_second = [&](float on) { return std::clamp(dot(first * on - offset, second) / ss, -1.0f, 1.0f); };
            put(from, on_second(from), 1);
            put(to, on_second(to), 2);
            return result;
        }
    }
    put(n.on_first, n.on_second, 0);
    return result;
}

Touch box_capsule(const Solid& box, Quat turn, Vec3 world_line, float skin, Vec3 offset, float reach, Fine fine) {
    Touch result;
    const Quat in = back(turn);
    const Vec3 middle = turned(in, offset), line = turned(in, world_line);  // as the box sees them
    const auto out_of_box = [&](float on) {
        const Vec3 p = middle + line * on;
        return p - Vec3{std::clamp(p.x, -box.half.x, box.half.x), std::clamp(p.y, -box.half.y, box.half.y), std::clamp(p.z, -box.half.z, box.half.z)};
    };
    // The distance to the box, squared, along the line is one valley: where its slope changes sign lies the nearest point.
    float low = -1, high = 1;
    for (int i = 0; i < 24; ++i) {
        const float on = (low + high) / 2;
        (dot(out_of_box(on), line) < 0 ? low : high) = on;
    }
    // An end that is as near is taken itself, and not almost.
    const float on = low == -1 ? -1.0f : high == 1 ? 1.0f : (low + high) / 2;
    Vec3 away = out_of_box(on);
    const float far = std::sqrt(dot(away, away));
    if (far > kNothing * fine.by) {
        away = away * (1 / far);
        if (far - skin > reach) {
            return result;
        }
    } else {  // the line itself is in the box: out through a face or across an edge, whichever is the shortest way
        float most = -std::numeric_limits<float>::infinity();
        const auto try_way = [&](Vec3 way, float less) {
            way = dot(way, middle) < 0 ? Vec3{} - way : way;
            const float gap = dot(way, middle) - std::abs(dot(way, line)) - box.half.x * std::abs(way.x) - box.half.y * std::abs(way.y) - box.half.z * std::abs(way.z);
            if (gap - less > most && !through_covered({Vec3{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, box.covered, way)) {
                most = gap - less, away = way;
            }
        };
        for (const Vec3 axis : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}}) {
            try_way(axis, 0);
        }
        for (const Vec3 axis : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}}) {
            if (const Vec3 across = cross(axis, line); dot(across, across) > kNothing * fine.by * fine.by) {
                try_way(unit(across), fine.of(0.004f));  // as with two boxes, a face is better by so much
            }
        }
        if (most == -std::numeric_limits<float>::infinity()) {
            return result;
        }
    }
    if (through_covered({Vec3{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, box.covered, away)) {
        return result;
    }
    result.away = turned(turn, away);
    const float wide = box.half.x * std::abs(away.x) + box.half.y * std::abs(away.y) + box.half.z * std::abs(away.z);
    const auto put = [&](float where, std::uint32_t name) {
        const Vec3 p = middle + line * where;
        if (const float gap = dot(p, away) - wide - skin; gap <= reach) {
            const Vec3 at = turned(turn, p - away * (skin + gap / 2));
            result.point[static_cast<std::size_t>(result.count++)] = {at, at - offset, gap, name};
        }
    };
    for (std::size_t i = 0; i < 3; ++i) {
        if (std::abs(part(away, i)) < kLiesFlat) {
            continue;
        }
        // Over a face: both ends of that part of the line that lies over it.
        float from = -1, to = 1;
        for (std::size_t k = 0; k < 3; ++k) {
            const float by = part(line, k), at = part(middle, k), half = part(box.half, k);
            if (k == i) {
                continue;
            }
            if (std::abs(by) < kNothing * fine.by) {
                to = std::abs(at) > half ? -2 : to;
                continue;
            }
            const float a = (-half - at) / by, b = (half - at) / by;
            from = std::max(from, std::min(a, b)), to = std::min(to, std::max(a, b));
        }
        if (from <= to) {
            put(from, 1);
            put(to, 2);
        }
    }
    // Just beside a face the nearest point is on its edge, and not over it.
    const float nearest = dot(middle + line * on, away) - wide - skin;
    if (std::all_of(result.point.begin(), result.point.begin() + result.count, [&](const TouchPoint& p) { return nearest < p.gap - fine.of(kNearer); })) {
        put(on, 0);
    }
    return result;
}

}  // namespace

Nearest nearest_of_lines(Vec3 first, Vec3 second, Vec3 offset) {  // Ericson, "Real-Time Collision Detection", 5.1.9
    const float ff = dot(first, first), ss = dot(second, second), fs = dot(first, second), fo = dot(first, offset), so = dot(second, offset);
    const float under = ff * ss - fs * fs;
    Nearest n;
    n.on_first = under > 1e-6f * ff * ss ? std::clamp((fo * ss - fs * so) / under, -1.0f, 1.0f) : 0;
    n.on_second = ss > 0 ? std::clamp((n.on_first * fs - so) / ss, -1.0f, 1.0f) : 0;
    n.on_first = ff > 0 ? std::clamp((n.on_second * fs + fo) / ff, -1.0f, 1.0f) : 0;
    n.between = offset + second * n.on_second - first * n.on_first;
    return n;
}

Touch touch_capsule(const Solid& a, Quat turn_a, const Solid& capsule, Quat turn, Vec3 offset, float reach, Fine fine) {
    const Vec3 line = turned(turn, {0, capsule.half.y, 0});
    const float skin = capsule.half.x;
    switch (a.shape) {
        case Shape::ball: return ball_capsule(a, line, skin, offset, reach, fine);
        case Shape::capsule: return capsule_capsule(turned(turn_a, {0, a.half.y, 0}), a.half.x, line, skin, offset, reach, fine);
        case Shape::hull:  // touch_hull() is for those
        case Shape::box: break;
    }
    return box_capsule(a, turn_a, line, skin, offset, reach, fine);
}

}  // namespace engine::rigid
