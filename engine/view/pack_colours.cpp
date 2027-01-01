// Four numbers for each point in 16 bytes (BC7). The format knows eight ways to write a block; these four are tried, and the one with the least error is taken:
//   mode 6   one line through all four numbers with 16 steps: the best for nearly everything that is smooth
//   mode 1   two lines through the colours with 8 steps, and 64 ways to part the points: where two things meet, and nothing is seen through
//   mode 7   the same through all four numbers, with 4 steps: the edge of a hole, where what is hidden has another colour
//   mode 5   a line of 4 steps for three of the numbers and one for the fourth by itself: where that one goes its own way. And all that is of a single colour,
//            for it hits every one exactly
// How a line is found, packed_line.hpp says.
#include <algorithm>
#include <array>
#include <cmath>

#include "engine/view/packed_blocks.hpp"
#include "engine/view/packed_line.hpp"
#include "engine/view/sixteen.hpp"

namespace engine::blocks {

namespace {

ColourBlock written_mode_6(Line line) {
    turn_for<kMode6>(line, 0);
    BitsOut out;
    out.put(1 << 6, 7);
    for (std::size_t c = 0; c < 4; ++c) {
        out.put(line.ends[0][c] >> 1, 7);
        out.put(line.ends[1][c] >> 1, 7);
    }
    out.put(line.ends[0][0] & 1, 1);
    out.put(line.ends[1][0] & 1, 1);
    for (std::size_t i = 0; i < kPoints; ++i) {
        out.put(static_cast<int>(line.index.of[i]), i == 0 ? 3 : 4);
    }
    return out.block();
}

// Modes 1 and 7 differ only in how many numbers and bits there are.
template <Way kWay>
ColourBlock written_in_two(std::array<Line, 2> lines, std::size_t parting) {
    constexpr bool kSolid = kWay.shared == Shared::by_both;  // mode 1 knows only solid points
    constexpr int kIndexBits = kWay.steps == 8 ? 3 : 2;
    turn_for<kWay>(lines[0], 0);
    turn_for<kWay>(lines[1], kShortInSecond[parting]);
    BitsOut out;
    out.put(kSolid ? 1 << 1 : 1 << 7, kSolid ? 2 : 8);
    out.put(static_cast<int>(parting), 6);
    for (std::size_t c = 0; c < (kSolid ? 3 : 4); ++c) {
        for (const Line& line : lines) {
            out.put(line.ends[0][c] >> 1, kWay.bits - 1);
            out.put(line.ends[1][c] >> 1, kWay.bits - 1);
        }
    }
    for (const Line& line : lines) {
        out.put(line.ends[0][0] & 1, 1);
        if (!kSolid) {
            out.put(line.ends[1][0] & 1, 1);
        }
    }
    for (std::size_t i = 0; i < kPoints; ++i) {
        out.put(static_cast<int>(lines[kSecond[parting] >> i & 1U].index.of[i]), i == 0 || i == kShortInSecond[parting] ? kIndexBits - 1 : kIndexBits);
    }
    return out.block();
}

ColourBlock written_mode_5(Line three, Line one, int apart) {
    turn_for<kMode5Three>(three, 0);
    turn_for<kMode5One>(one, 0);
    BitsOut out;
    out.put(1 << 5, 6);
    out.put(apart, 2);
    for (std::size_t c = 0; c < 3; ++c) {
        out.put(three.ends[0][c], 7);
        out.put(three.ends[1][c], 7);
    }
    out.put(one.ends[0][0], 8);
    out.put(one.ends[1][0], 8);
    for (const Line* const line : {&three, &one}) {
        for (std::size_t i = 0; i < kPoints; ++i) {
            out.put(static_cast<int>(line->index.of[i]), i == 0 ? 1 : 2);
        }
    }
    return out.block();
}

// For each number from 0 to 255 two ends of 7 bits that have it at the second of their four steps.
struct Exact {
    std::array<std::array<std::uint8_t, 2>, 256> ends{};
    std::array<bool, 256> found{};
};
constexpr Exact exact_ends() {
    Exact out;
    for (int apart = 0; apart < 8; ++apart) {  // the nearest two first
        for (int low = 0; low + apart < 128; ++low) {
            for (const bool up : {true, false}) {
                const int from = up ? low : low + apart, to = up ? low + apart : low;
                const auto number = static_cast<std::size_t>(between(widened(from, 7), widened(to, 7), share_of(1, 4)));
                if (!out.found[number]) {
                    out.found[number] = true;
                    out.ends[number] = {static_cast<std::uint8_t>(from), static_cast<std::uint8_t>(to)};
                }
            }
        }
    }
    return out;
}
constexpr Exact kExact = exact_ends();
static_assert(std::ranges::all_of(kExact.found, [](bool found) { return found; }));

ColourBlock of_one_colour(const std::array<std::uint8_t, 4>& colour) {
    Line three, one;
    for (std::size_t c = 0; c < 3; ++c) {
        three.ends[0][c] = kExact.ends[colour[c]][0];
        three.ends[1][c] = kExact.ends[colour[c]][1];
    }
    three.index = all_sixteen(1);
    one.ends[0][0] = one.ends[1][0] = colour[3];
    return written_mode_5(three, one, 0);
}

// Which partings are worth a try: for all 64 how much is left of the spread of the points if each half gets its best line. The longest axis of a cloud
// is a little less than the root of the sum of the squares of all its spreads, and that is enough to choose by. 16 partings at once.
constexpr std::size_t kTries = 6;
struct InSecond {
    std::array<std::array<Sixteen, kPoints>, kPartings / 16> of;  // [partings][point]: 1 if it is in the second half
};
InSecond in_second() {
    InSecond out;
    for (std::size_t p = 0; p < kPartings; ++p) {
        for (std::size_t i = 0; i < kPoints; ++i) {
            out.of[p / 16][i].of[p % 16] = static_cast<float>(kSecond[p] >> i & 1);
        }
    }
    return out;
}
// What was added up over the points of one half: how many there are, each number, and the products of any two.
struct Sums {
    Sixteen many;
    std::array<Sixteen, kMostNumbers> one{};
    std::array<std::array<Sixteen, kMostNumbers>, kMostNumbers> two{};  // [a][b] only where a <= b
};
Sixteen left_over(const Sums& sums, std::size_t numbers, float of_steps) {
    const Sixteen one_by_many{all_sixteen(1).of / sums.many.of};
    Sixteen all, squares;
    for (std::size_t a = 0; a < numbers; ++a) {
        for (std::size_t b = a; b < numbers; ++b) {
            const Sixteen spread = sums.two[a][b] - sums.one[a] * sums.one[b] * one_by_many;
            all = a == b ? all + spread : all;
            squares = squares + spread * spread * (a == b ? 1.0F : 2.0F);
        }
    }
    Sixteen longest;
    for (std::size_t i = 0; i < 16; ++i) {
        longest.of[i] = squares.of[i] > 0 ? std::sqrt(squares.of[i]) : 0;
    }
    return all - longest * (1 - of_steps);
}
template <Way kWay>
std::array<std::size_t, kTries> likely_partings(const Cloud& cloud, float& least) {
    static const InSecond kIn = in_second();
    constexpr float kOfSteps = 1.0F / ((kWay.steps - 1) * (kWay.steps - 1));  // what the rounding to steps adds, as a share of what lies along the line
    Numbers4 off;
    std::array<std::array<Sixteen, kMostNumbers>, kMostNumbers> products;
    Sums total;
    total.many = all_sixteen(static_cast<float>(kPoints));
    for (std::size_t a = 0; a < cloud.numbers; ++a) {
        off[a] = cloud.seen[a] + -(sum(cloud.seen[a]) / static_cast<float>(kPoints));  // small numbers, or their squares would be rounded
        total.one[a] = all_sixteen(sum(off[a]));
        for (std::size_t b = 0; b <= a; ++b) {
            products[b][a] = off[b] * off[a];
            total.two[b][a] = all_sixteen(sum(products[b][a]));
        }
    }
    std::array<float, kPartings> left{};
    for (std::size_t g = 0; g < kIn.of.size(); ++g) {
        Sums second, first;
        for (std::size_t i = 0; i < kPoints; ++i) {
            second.many = second.many + kIn.of[g][i];
        }
        first.many = total.many - second.many;
        for (std::size_t a = 0; a < cloud.numbers; ++a) {
            for (std::size_t i = 0; i < kPoints; ++i) {
                second.one[a] = second.one[a] + kIn.of[g][i] * off[a].of[i];
            }
            first.one[a] = total.one[a] - second.one[a];
            for (std::size_t b = a; b < cloud.numbers; ++b) {
                for (std::size_t i = 0; i < kPoints; ++i) {
                    second.two[a][b] = second.two[a][b] + kIn.of[g][i] * products[a][b].of[i];
                }
                first.two[a][b] = total.two[a][b] - second.two[a][b];
            }
        }
        const Sixteen both = left_over(first, cloud.numbers, kOfSteps) + left_over(second, cloud.numbers, kOfSteps);
        for (std::size_t i = 0; i < 16; ++i) {
            left[g * 16 + i] = both.of[i];
        }
    }
    std::array<std::size_t, kPartings> order;
    for (std::size_t p = 0; p < kPartings; ++p) {
        order[p] = p;
    }
    std::array<std::size_t, kTries> out;
    std::partial_sort_copy(order.begin(), order.end(), out.begin(), out.end(), [&](std::size_t a, std::size_t b) { return left[a] != left[b] ? left[a] < left[b] : a < b; });
    least = left[out[0]];
    return out;
}

struct Found {
    ColourBlock block{};
    float error = kNever;
};

template <Way kWay>
void try_in_two(const Cloud& whole, Found& found) {
    Cloud all = whole;
    all.numbers = kWay.shared == Shared::by_both ? 3 : 4;
    float least = 0;
    const std::array<std::size_t, kTries> likely = likely_partings<kWay>(all, least);
    if (least >= found.error) {
        return;
    }
    struct Pair {
        std::array<Line, 2> lines;
        std::size_t parting = 0;
        float error = kNever;
    };
    const auto half = [&](std::size_t parting, std::size_t line) {
        Cloud out = all;
        for (std::size_t i = 0; i < kPoints; ++i) {
            out.count.of[i] = (kSecond[parting] >> i & 1U) == line ? 1.0F : 0.0F;
        }
        return out;
    };
    std::array<Pair, kTries> pairs;
    for (std::size_t t = 0; t < kTries; ++t) {
        pairs[t].parting = likely[t];
        for (std::size_t line = 0; line < 2; ++line) {
            pairs[t].lines[line] = first_line<kWay>(half(likely[t], line), false, 1);
        }
        pairs[t].error = pairs[t].lines[0].error + pairs[t].lines[1].error;
    }
    std::ranges::stable_sort(pairs, {}, &Pair::error);
    for (std::size_t t = 0; t < 2; ++t) {  // the best two with all care
        Pair& pair = pairs[t];
        for (std::size_t line = 0; line < 2; ++line) {
            polish<kWay>(half(pair.parting, line), pair.lines[line], false, 3);
        }
        pair.error = pair.lines[0].error + pair.lines[1].error;
        if (pair.error < found.error) {
            found = {written_in_two<kWay>(pair.lines, pair.parting), pair.error};
        }
    }
}

// `apart`: which number goes by itself: 0 the fourth, or 1 to 3 the first to the third.
void try_mode_5(const Cloud& all, int apart, Found& found) {
    Cloud three = all;
    three.numbers = 3;
    // Each number is weighed by itself here: what the one that is apart gets wrong, the others do not know.
    std::array<std::size_t, 4> from{0, 1, 2, 3};
    if (apart > 0) {
        std::swap(from[3], from[static_cast<std::size_t>(apart - 1)]);
    }
    three.scale = {{}, 1};
    for (std::size_t c = 0; c < 3; ++c) {
        three.raw[c] = all.raw[from[c]];
        three.scale.row[c][c] = alone(all.scale, from[c]);
    }
    three.raw[3] = {};
    three.seen = seen_by(three.scale, three.raw);
    Cloud one = three;
    one.numbers = 1;
    one.scale = kNumbers;
    one.raw[0] = one.seen[0] = all.raw[from[3]];

    Line line = first_line<kMode5Three>(three, false, 2);
    polish<kMode5Three>(three, line, false, 2);
    Line single = first_line<kMode5One>(one, false, 3);
    polish<kMode5One>(one, single, false, 3);
    const ColourBlock block = written_mode_5(line, single, apart);
    Numbers4 off;  // and now as it is really weighed
    const ColourPoints made = unpack(block);
    for (std::size_t i = 0; i < kPoints; ++i) {
        for (std::size_t c = 0; c < 4; ++c) {
            off[c].of[i] = static_cast<float>(made[i][c]) - all.raw[c].of[i];
        }
    }
    off = seen_by(all.scale, off);
    const float error = sum(off[0] * off[0] + off[1] * off[1] + off[2] * off[2] + off[3] * off[3]);
    if (error < found.error) {
        found = {block, error};
    }
}

}  // namespace

ColourBlock pack(const ColourPoints& points, PackedFor judge) {
    if (std::ranges::all_of(points, [&](const auto& point) { return point == points[0]; })) {
        return of_one_colour(points[0]);
    }
    Cloud all;
    all.scale = judge == PackedFor::eye ? kEye : kNumbers;
    all.numbers = kMostNumbers;
    all.count = all_sixteen(1);
    bool solid = true;
    for (std::size_t i = 0; i < kPoints; ++i) {
        for (std::size_t c = 0; c < kMostNumbers; ++c) {
            all.raw[c].of[i] = static_cast<float>(points[i][c]);
        }
        solid = solid && points[i][3] == 255;
    }
    all.seen = seen_by(all.scale, all.raw);

    Line line = first_line<kMode6>(all, solid, 3);
    polish<kMode6>(all, line, solid, 3);
    Found found{written_mode_6(line), line.error};
    constexpr float kGood = 16 * 0.5F;  // so small a mistake nobody sees, and mode 6 is then the one that fits best to its neighbours
    if (found.error > kGood) {
        if (solid) {
            try_in_two<kMode1>(all, found);
        } else {
            try_in_two<kMode7>(all, found);
        }
        for (int apart = 0; apart < 4 && found.error > kGood; ++apart) {
            try_mode_5(all, apart, found);
        }
    }
    return found.block;
}

}  // namespace engine::blocks
