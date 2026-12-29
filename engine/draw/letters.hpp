// Letters of 5 x 7 points. They are made of small boxes and not of a picture, so they are sharp at every whole size.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace engine {

// Five columns from left to right. In each, bit 0 is the top row. The capital letters stand in rows 3 to 9; above them is
// room for accents, below them for the tail of a c.
struct Letter {
    static constexpr int kWide = 5, kAbove = 3, kHigh = 7, kRows = kAbove + kHigh + 1;
    std::array<std::uint16_t, kWide> columns{};
    int first = 0, width = kWide;  // the columns that are used: an i needs less room than an m
};

// ASCII, the accents of western Europe and of Maori, and a few signs. Everything else is a question mark.
Letter letter_of(char32_t sign);

// Takes the next sign from UTF-8 text. What is not proper UTF-8 becomes U+FFFD, one byte at a time.
char32_t take_sign(std::string_view& text);

}  // namespace engine
