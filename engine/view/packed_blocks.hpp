// Single blocks of 4 x 4 points, for packed_picture.cpp and its test. packed_picture.hpp is what others want.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "engine/view/packed_picture.hpp"

namespace engine::blocks {

inline constexpr std::size_t kPoints = 16;                            // from the upper left, row by row
using ColourPoints = std::array<std::array<std::uint8_t, 4>, kPoints>;  // red, green, blue, solid
using NumberPoints = std::array<std::uint8_t, kPoints>;
using ColourBlock = std::array<std::uint8_t, 16>;  // BC7
using NumberBlock = std::array<std::uint8_t, 8>;   // BC4; BC5 is two of these

ColourBlock pack(const ColourPoints& points, PackedFor judge);
NumberBlock pack(const NumberPoints& points);
ColourPoints unpack(const ColourBlock& block);
NumberPoints unpack(const NumberBlock& block);

// WHAT THE FORMAT SAYS, for both directions.

// Between its two ends a line has 4, 8 or 16 steps; this is how far along each lies, in 64ths: i * 64 / (steps - 1), rounded.
constexpr int share_of(int index, int steps) { return (index * 128 + steps - 1) / (2 * (steps - 1)); }
constexpr int between(int from, int to, int share) { return ((64 - share) * from + share * to + 32) >> 6; }
constexpr int widened(int value, int bits) { return value << (8 - bits) | value >> (2 * bits - 8); }  // to 8 bits; the highest bits come again at the end

// The 64 ways in which modes 1 and 7 part a block in two: bit i says whether point i belongs to the second line.
inline constexpr std::size_t kPartings = 64;
inline constexpr std::array<std::uint16_t, kPartings> kSecond{
    0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,  //
    0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,  //
    0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660,  //
    0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22};
// Of each line one point is written with a bit less: its index lies in the first half, and whoever packs turns the line round until it does. In the
// first line that is point 0, in the second this one.
inline constexpr std::array<std::uint8_t, kPartings> kShortInSecond{
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2,  2,  //
    15, 15, 6,  8,  2,  8,  15, 15, 2,  8,  2,  2,  2,  15, 15, 6,  6,  2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};

class BitsOut {  // the lowest bit of the first byte comes first
public:
    void put(int value, int bits) {
        for (int i = 0; i < bits; ++i, ++at_) {
            block_[at_ / 8] = static_cast<std::uint8_t>(block_[at_ / 8] | (value >> i & 1) << at_ % 8);
        }
    }
    const ColourBlock& block() const { return block_; }

private:
    ColourBlock block_{};
    std::size_t at_ = 0;
};
class BitsIn {
public:
    explicit BitsIn(const ColourBlock& block) : block_(block) {}
    int take(int bits) {
        int value = 0;
        for (int i = 0; i < bits; ++i, ++at_) {
            value |= (block_[at_ / 8] >> at_ % 8 & 1) << i;
        }
        return value;
    }

private:
    const ColourBlock& block_;
    std::size_t at_ = 0;  // every mode takes 128 bits in all, whatever they say
};

}  // namespace engine::blocks
