// How a line through the points of a block is found, for pack_colours.cpp. In three steps: the direction in which the points are spread most; the ends that fit best
// to the steps that the points then have (least squares); and then each end a little this way and that, since it had to be rounded.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

#include "engine/view/packed_blocks.hpp"
#include "engine/view/sixteen.hpp"

namespace engine::blocks {

inline constexpr float kNever = std::numeric_limits<float>::max();
inline constexpr std::size_t kMostNumbers = 4;

// How mistakes are weighed. The eye sees a wrong brightness sooner than a wrong tint, so a colour becomes its brightness (the shares of Rec. 709, whose
// primaries a screen has) and how much red and blue differ from that. In this space a mistake is as large as it is far.
struct Scale {
    std::array<std::array<float, 3>, 3> row;
    float solid;
};
inline constexpr float kRed = 0.2126F, kGreen = 0.7152F, kBlue = 0.0722F;
inline constexpr float kBright = 1.5F, kRedness = 0.9F, kBlueness = 0.7F;  // together so that grey weighs about as much as with plain numbers
inline constexpr Scale kEye{{{{kBright * kRed, kBright * kGreen, kBright * kBlue},
                       {kRedness * (1 - kRed), -kRedness * kGreen, -kRedness * kBlue},
                       {-kBlueness * kRed, -kBlueness * kGreen, kBlueness * (1 - kBlue)}}},
                     1.5F};
inline constexpr Scale kNumbers{{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}, 1};
// How much a mistake counts that only this one number has.
inline float alone(const Scale& scale, std::size_t number) {
    float squares = 0;
    for (std::size_t r = 0; number < 3 && r < 3; ++r) {
        squares += scale.row[r][number] * scale.row[r][number];
    }
    return number < 3 ? std::sqrt(squares) : scale.solid;
}

using Numbers4 = std::array<Sixteen, kMostNumbers>;
inline Numbers4 seen_by(const Scale& scale, const Numbers4& raw) {
    Numbers4 out;
    for (std::size_t r = 0; r < 3; ++r) {
        out[r] = raw[0] * scale.row[r][0] + raw[1] * scale.row[r][1] + raw[2] * scale.row[r][2];
    }
    out[3] = raw[3] * scale.solid;
    return out;
}

struct Cloud {  // points, and which of them count
    Numbers4 raw, seen;
    Sixteen count;  // 1 or 0
    Scale scale;
    std::size_t numbers;  // the first 1, 3 or 4 of them
};

// What a mode says of the ends of a line.
enum class Shared : std::uint8_t { nothing, by_end, by_both };  // whether the numbers of an end have one more bit, and both ends the same
struct Way {
    int steps, bits;  // `bits` of an end with the shared one
    Shared shared;
};
inline constexpr Way kMode1{8, 7, Shared::by_both}, kMode5Three{4, 7, Shared::nothing}, kMode5One{4, 8, Shared::nothing}, kMode6{16, 8, Shared::by_end}, kMode7{4, 6, Shared::by_end};

using End = std::array<int, kMostNumbers>;  // with as many bits as the way has
struct Line {
    std::array<End, 2> ends{};
    Sixteen index;
    float error = kNever;
};

template <Way kWay>
Line tried(const Cloud& cloud, const std::array<End, 2>& ends) {
    constexpr auto kLast = static_cast<float>(kWay.steps - 1);
    Line out{ends, {}, 0};
    std::array<float, kMostNumbers> from{}, along{};
    for (std::size_t c = 0; c < cloud.numbers; ++c) {
        const int low = widened(ends[0][c], kWay.bits);
        from[c] = static_cast<float>(low);
        along[c] = static_cast<float>(widened(ends[1][c], kWay.bits) - low);
    }
    std::array<float, kMostNumbers> seen_from = from, seen_along = along;
    if (cloud.numbers > 1) {
        for (std::size_t r = 0; r < 3; ++r) {
            seen_from[r] = from[0] * cloud.scale.row[r][0] + from[1] * cloud.scale.row[r][1] + from[2] * cloud.scale.row[r][2];
            seen_along[r] = along[0] * cloud.scale.row[r][0] + along[1] * cloud.scale.row[r][1] + along[2] * cloud.scale.row[r][2];
        }
        seen_from[3] *= cloud.scale.solid;
        seen_along[3] *= cloud.scale.solid;
    }
    Sixteen where;
    float length = 0;
    for (std::size_t c = 0; c < cloud.numbers; ++c) {
        where = where + (cloud.seen[c] + -seen_from[c]) * seen_along[c];
        length += seen_along[c] * seen_along[c];
    }
    out.index = cut(in_bounds(where * (length > 0 ? kLast / length : 0), 0, kLast) + 0.5F);
    const Sixteen share = cut(out.index * (64 / kLast) + 0.5F);  // share_of(), for it never lies half way
    Numbers4 off;
    for (std::size_t c = 0; c < cloud.numbers; ++c) {
        // between(): of a sum that is never negative
        off[c] = cut((share * along[c] + (64 * from[c] + 32)) * (1 / 64.0F)) - cloud.raw[c];
    }
    if (cloud.numbers > 1) {
        off = seen_by(cloud.scale, off);
    }
    Sixteen all;
    for (std::size_t c = 0; c < cloud.numbers; ++c) {
        all = all + off[c] * off[c];
    }
    out.error = sum(all * cloud.count);
    return out;
}

using FineEnds = std::array<std::array<float, kMostNumbers>, 2>;  // before they are rounded

// The ends that fit best if each point lies so far along. Each number has its own best ends, however the numbers are weighed.
inline FineEnds fitted(const Cloud& cloud, const Sixteen& share) {
    const Sixteen up = share * cloud.count, down = cloud.count - up;
    const float dd = sum(down * down), du = sum(down * up), uu = sum(up * up), determinant = dd * uu - du * du;
    FineEnds out{};
    for (std::size_t c = 0; c < cloud.numbers; ++c) {
        const float d = sum(down * cloud.raw[c]), u = sum(up * cloud.raw[c]);
        if (determinant > 1e-3F) {
            out[0][c] = std::clamp((d * uu - u * du) / determinant, 0.0F, 255.0F);
            out[1][c] = std::clamp((u * dd - d * du) / determinant, 0.0F, 255.0F);
        } else {  // all at one place
            out[0][c] = out[1][c] = (d + u) / std::max(sum(cloud.count), 1.0F);
        }
    }
    return out;
}

// How far each point lies along the direction in which they are spread most: 0 to 1.
inline Sixteen spread(const Cloud& cloud) {
    const float many = std::max(sum(cloud.count), 1.0F);
    Numbers4 off;
    for (std::size_t c = 0; c < cloud.numbers; ++c) {
        off[c] = (cloud.seen[c] + -(sum(cloud.seen[c] * cloud.count) / many)) * cloud.count;
    }
    std::array<std::array<float, kMostNumbers>, kMostNumbers> with{};
    std::size_t widest = 0;
    for (std::size_t a = 0; a < cloud.numbers; ++a) {
        for (std::size_t b = a; b < cloud.numbers; ++b) {
            with[a][b] = with[b][a] = sum(off[a] * off[b]);
        }
        widest = with[a][a] > with[widest][widest] ? a : widest;
    }
    std::array<float, kMostNumbers> direction = with[widest];
    for (int round = 0; round < 6; ++round) {
        float largest = 0;
        for (const float d : direction) {
            largest = std::max(largest, std::abs(d));
        }
        if (largest <= 0) {
            return {};
        }
        std::array<float, kMostNumbers> next{};
        for (std::size_t a = 0; a < cloud.numbers; ++a) {
            for (std::size_t b = 0; b < cloud.numbers; ++b) {
                next[a] += with[a][b] * (direction[b] / largest);
            }
        }
        direction = next;
    }
    Sixteen along;
    for (std::size_t c = 0; c < cloud.numbers; ++c) {
        along = along + off[c] * direction[c];
    }
    // Points that do not count lie at 0, as the mean does, and so between the others.
    const float low = least_of(along), high = -least_of(along * -1.0F);
    return high > low ? (along + -low) * (1 / (high - low)) : Sixteen{};
}

// All ways to round the ends: one for each choice of the shared bits.
template <Way kWay>
Line rounded(const Cloud& cloud, const FineEnds& fine, bool solid) {
    constexpr int kChoices = kWay.shared == Shared::nothing ? 1 : kWay.shared == Shared::by_both ? 2 : 4;
    constexpr int kMost = (1 << kWay.bits) - 1, kApart = kWay.shared == Shared::nothing ? 1 : 2;
    Line best;
    for (int choice = solid && kWay.shared == Shared::by_end ? kChoices - 1 : 0; choice < kChoices; ++choice) {  // 255 is odd, so what is solid leaves no choice
        std::array<End, 2> ends{};
        for (std::size_t end = 0; end < 2; ++end) {
            const int shared = kWay.shared == Shared::by_both ? choice : choice >> end & 1;
            for (std::size_t c = 0; c < cloud.numbers; ++c) {
                const float wanted = fine[end][c] * (static_cast<float>(kMost) / 255.0F);
                const int whole = static_cast<int>(std::floor((wanted - static_cast<float>(shared)) / static_cast<float>(kApart) + 0.5F));
                ends[end][c] = std::clamp(whole, 0, kMost / kApart) * kApart + shared;
            }
        }
        const Line next = tried<kWay>(cloud, ends);
        if (next.error < best.error) {
            best = next;
        }
    }
    return best;
}

template <Way kWay>
Line first_line(const Cloud& cloud, bool solid, int rounds) {
    constexpr auto kLast = static_cast<float>(kWay.steps - 1);
    Line best = rounded<kWay>(cloud, fitted(cloud, cut(spread(cloud) * kLast + 0.5F) * (1 / kLast)), solid);
    for (int round = 0; round < rounds && best.error > 0; ++round) {
        const Line next = rounded<kWay>(cloud, fitted(cloud, best.index * (1 / kLast)), solid);
        if (next.error >= best.error) {
            break;
        }
        best = next;
    }
    return best;
}

// One number of one end, or of both, a step up or down, as long as it helps.
template <Way kWay>
void polish(const Cloud& cloud, Line& best, bool solid, int rounds) {
    constexpr int kMost = (1 << kWay.bits) - 1, kApart = kWay.shared == Shared::nothing ? 1 : 2;
    const std::size_t numbers = solid && cloud.numbers == kMostNumbers ? 3 : cloud.numbers;
    for (int round = 0; round < rounds && best.error > 0; ++round) {
        const float before = best.error;
        for (std::size_t c = 0; c < numbers; ++c) {
            for (int move = 0; move < 8; ++move) {
                constexpr std::array<std::array<int, 2>, 8> kMoves{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}}};
                std::array<End, 2> ends = best.ends;
                ends[0][c] += kMoves[static_cast<std::size_t>(move)][0] * kApart;
                ends[1][c] += kMoves[static_cast<std::size_t>(move)][1] * kApart;
                if (std::min(ends[0][c], ends[1][c]) < 0 || std::max(ends[0][c], ends[1][c]) > kMost) {
                    continue;
                }
                const Line next = tried<kWay>(cloud, ends);
                if (next.error < best.error) {
                    best = next;
                }
            }
        }
        if (best.error >= before) {
            break;
        }
    }
}

// The index of this point has to lie in the first half. Turned round, a line gives the very same points.
template <Way kWay>
void turn_for(Line& line, std::size_t point) {
    constexpr int kHalf = kWay.steps / 2;
    if (line.index.of[point] >= static_cast<float>(kHalf)) {
        std::swap(line.ends[0], line.ends[1]);
        line.index = all_sixteen(static_cast<float>(kWay.steps - 1)) - line.index;
    }
}

}  // namespace engine::blocks
