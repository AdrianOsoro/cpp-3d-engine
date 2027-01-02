// One number for each point in 8 bytes (BC4): two ends, and for each point which of the steps between them it is.
#include <algorithm>
#include <cmath>

#include "engine/view/packed_blocks.hpp"
#include "engine/view/sixteen.hpp"

namespace engine::blocks {

namespace {

struct Ends {
    int low = 0, high = 0;
    bool outer = false;  // five parts between the ends, and besides them 0 and 255. Otherwise seven parts
    int parts() const { return outer ? 5 : 7; }
};
struct Tried {
    Ends ends;
    Sixteen steps;  // of each point, from the low end up; -1: it is 0, and one more than there are parts: it is 255
    float error = 0;
};

// The card keeps more than 8 bits of the steps between, so mistakes are measured beside their exact place.
Tried tried(const Sixteen& points, const Ends& ends) {
    const float low = static_cast<float>(ends.low), parts = static_cast<float>(ends.parts()), part = static_cast<float>(ends.high - ends.low) / parts;
    const float per_number = ends.high > ends.low ? 1 / part : 0;
    Tried out{ends, cut(in_bounds((points + -low) * per_number, 0, parts) + 0.5F), 0};
    Sixteen off = points - (out.steps * part + low);
    off = off * off;
    if (ends.outer) {
        const Sixteen from_none = points * points, from_all = (points + -255.0F) * (points + -255.0F);
        out.steps.of = from_none.of < off.of ? all_sixteen(-1).of : out.steps.of;
        off = least(off, from_none);
        out.steps.of = from_all.of < off.of ? all_sixteen(parts + 1).of : out.steps.of;
        off = least(off, from_all);
    }
    out.error = sum(off);
    return out;
}

// The ends that fit best to the steps that the points have now: least squares.
Ends fitted(const Sixteen& points, const Tried& now) {
    const float parts = static_cast<float>(now.ends.parts());
    Sixteen there = all_sixteen(1);
    if (now.ends.outer) {
        there.of = now.steps.of < 0.0F ? Sixteen{}.of : there.of;
        there.of = now.steps.of > parts ? Sixteen{}.of : there.of;
    }
    const Sixteen up = now.steps * (1 / parts) * there, down = there - up;
    const float dd = sum(down * down), du = sum(down * up), uu = sum(up * up), determinant = dd * uu - du * du;
    if (determinant < 1e-3F) {
        return now.ends;
    }
    const float d = sum(down * points), u = sum(up * points);
    const auto whole = [&](float end) { return static_cast<int>(std::floor(std::clamp(end / determinant, 0.0F, 255.0F) + 0.5F)); };
    const int a = whole(d * uu - u * du), b = whole(u * dd - d * du);
    return {std::min(a, b), std::max(a, b), now.ends.outer};
}

Tried best(const Sixteen& points, const Ends& from) {
    Tried best = tried(points, from);
    for (int round = 0; round < 3 && best.error > 0; ++round) {
        const Tried next = tried(points, fitted(points, best));
        if (next.error >= best.error) {
            break;
        }
        best = next;
    }
    // Then one end or both a little further, as long as that helps: what was rounded may have been rounded the wrong way.
    for (bool better = true; better && best.error > 0;) {
        better = false;
        const Ends start = best.ends;
        for (int low = std::max(start.low - 2, 0); low <= start.low + 2; ++low) {
            for (int high = std::max(start.high - 2, low + 1); high <= std::min(start.high + 2, 255); ++high) {
                const Tried next = tried(points, {low, high, start.outer});
                if (next.error < best.error) {
                    best = next;
                    better = true;
                }
            }
        }
    }
    return best;
}

}  // namespace

NumberBlock pack(const NumberPoints& numbers) {
    Sixteen points;
    Ends all{255, 0, false}, inner{255, 0, true};
    for (std::size_t i = 0; i < kPoints; ++i) {
        const int number = numbers[i];
        points.of[i] = static_cast<float>(number);
        all = {std::min(all.low, number), std::max(all.high, number), false};
        if (number > 0 && number < 255) {
            inner = {std::min(inner.low, number), std::max(inner.high, number), true};
        }
    }
    if (all.low == all.high) {  // all alike: both ends are that number, and every index is 0
        return {static_cast<std::uint8_t>(all.low), static_cast<std::uint8_t>(all.low)};
    }
    Tried found = best(points, all);
    if (found.error > 0 && (all.low == 0 || all.high == 255)) {
        const Tried other = best(points, inner.low <= inner.high ? inner : Ends{0, 255, true});
        if (other.error < found.error) {
            found = other;
        }
    }
    // Which of the two ways it is, the order of the ends says: seven parts if the first is the larger one.
    const Ends ends = found.ends;
    NumberBlock out{static_cast<std::uint8_t>(ends.outer ? ends.low : ends.high), static_cast<std::uint8_t>(ends.outer ? ends.high : ends.low)};
    std::uint64_t indices = 0;
    for (std::size_t i = 0; i < kPoints; ++i) {
        const int step = static_cast<int>(found.steps.of[i]), from_first = ends.outer ? step : ends.parts() - step;
        int index = from_first == 0 ? 0 : from_first == ends.parts() ? 1 : from_first + 1;
        if (ends.outer && step < 0) {
            index = 6;
        } else if (ends.outer && step > ends.parts()) {
            index = 7;
        }
        indices |= static_cast<std::uint64_t>(index) << 3 * i;
    }
    for (std::size_t i = 2; i < out.size(); ++i) {
        out[i] = static_cast<std::uint8_t>(indices >> 8 * (i - 2));
    }
    return out;
}

}  // namespace engine::blocks
