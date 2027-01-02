// The way back from a block to its points, as the format lays it down. Every number that is read stays in its bounds by how many bits it has, so a
// block may hold anything.
#include "engine/view/packed_blocks.hpp"

#include <utility>

namespace engine::blocks {

namespace {

// Mode 1: two lines through red, green and blue, each with eight steps. Ends of 6 bits, and one more that both ends of a line share.
// Mode 7: two lines through all four numbers, each with four steps. Ends of 5 bits, and one more that all numbers of an end share.
ColourPoints two_lines(BitsIn& in, bool solid) {
    const auto parting = static_cast<std::size_t>(in.take(6));
    const std::size_t numbers = solid ? 3 : 4;
    const int bits = solid ? 6 : 5, index_bits = solid ? 3 : 2;
    int ends[4][4];  // of each number: the first line from and to, the second from and to
    for (std::size_t c = 0; c < numbers; ++c) {
        for (int& end : ends[c]) {
            end = in.take(bits) << 1;
        }
    }
    int shared = 0;
    for (std::size_t end = 0; end < 4; ++end) {
        shared = solid && end % 2 == 1 ? shared : in.take(1);
        for (std::size_t c = 0; c < numbers; ++c) {
            ends[c][end] = widened(ends[c][end] | shared, bits + 1);
        }
    }
    ColourPoints out;
    for (std::size_t i = 0; i < kPoints; ++i) {
        const std::size_t line = kSecond[parting] >> i & 1U;
        const int share = share_of(in.take(i == 0 || i == kShortInSecond[parting] ? index_bits - 1 : index_bits), 1 << index_bits);
        out[i][3] = 255;
        for (std::size_t c = 0; c < numbers; ++c) {
            out[i][c] = static_cast<std::uint8_t>(between(ends[c][2 * line], ends[c][2 * line + 1], share));
        }
    }
    return out;
}

// Mode 5: a line of four steps through three of the numbers, with ends of 7 bits, and one for the fourth alone, with 8. Which one is alone it says first.
ColourPoints one_apart(BitsIn& in) {
    const auto apart = static_cast<std::size_t>(in.take(2));
    int ends[4][2];
    for (std::size_t c = 0; c < 4; ++c) {
        for (int& end : ends[c]) {
            end = c < 3 ? widened(in.take(7), 7) : in.take(8);
        }
    }
    ColourPoints out;
    for (std::size_t from = 0; from < 4; from += 3) {  // first the indices of the three, then those of the one
        for (std::size_t i = 0; i < kPoints; ++i) {
            const int share = share_of(in.take(i == 0 ? 1 : 2), 4);
            for (std::size_t c = from; c < (from == 0 ? 3U : 4U); ++c) {
                out[i][c] = static_cast<std::uint8_t>(between(ends[c][0], ends[c][1], share));
            }
        }
    }
    if (apart > 0) {
        for (auto& point : out) {
            std::swap(point[3], point[apart - 1]);
        }
    }
    return out;
}

// Mode 6: one line of 16 steps through all four. Ends of 7 bits, and an eighth that all four numbers of an end share.
ColourPoints one_line(BitsIn& in) {
    int ends[4][2];
    for (auto& number : ends) {
        for (int& end : number) {
            end = in.take(7) << 1;
        }
    }
    for (std::size_t end = 0; end < 2; ++end) {
        const int shared = in.take(1);
        for (auto& number : ends) {
            number[end] |= shared;
        }
    }
    ColourPoints out;
    for (std::size_t i = 0; i < kPoints; ++i) {
        const int share = share_of(in.take(i == 0 ? 3 : 4), 16);
        for (std::size_t c = 0; c < 4; ++c) {
            out[i][c] = static_cast<std::uint8_t>(between(ends[c][0], ends[c][1], share));
        }
    }
    return out;
}

}  // namespace

ColourPoints unpack(const ColourBlock& block) {
    BitsIn in(block);
    int mode = 0;  // as many zeros as stand before the first one
    while (mode < 8 && in.take(1) == 0) {
        ++mode;
    }
    switch (mode) {
        case 1: return two_lines(in, true);
        case 5: return one_apart(in);
        case 6: return one_line(in);
        case 7: return two_lines(in, false);
        default: return {};
    }
}

NumberPoints unpack(const NumberBlock& block) {
    const int first = block[0], second = block[1];
    std::array<int, 8> steps{first, second, 0, 0, 0, 0, 0, 255};
    const int parts = first > second ? 7 : 5;  // seven parts from one to the other, or five and also 0 and 255
    for (int i = 1; i < parts; ++i) {
        steps[static_cast<std::size_t>(i + 1)] = ((parts - i) * first + i * second + parts / 2) / parts;
    }
    std::uint64_t indices = 0;
    for (std::size_t i = 2; i < block.size(); ++i) {
        indices |= static_cast<std::uint64_t>(block[i]) << 8 * (i - 2);
    }
    NumberPoints out;
    for (std::size_t i = 0; i < kPoints; ++i) {
        out[i] = static_cast<std::uint8_t>(steps[indices >> 3 * i & 7U]);
    }
    return out;
}

}  // namespace engine::blocks
