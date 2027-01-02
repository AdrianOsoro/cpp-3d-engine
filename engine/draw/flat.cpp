#include "engine/draw/flat.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

#include "engine/draw/letters.hpp"

namespace engine {

namespace {

constexpr Colour kShadow{0, 0, 0, 170};

std::int16_t short_of(int value) {
    using Limits = std::numeric_limits<std::int16_t>;
    return static_cast<std::int16_t>(std::clamp<int>(value, Limits::min(), Limits::max()));
}

// A letter as what is drawn of it: boxes one point high, counted from where it begins and from the top of a capital.
struct Strokes {
    struct Stroke {
        std::int8_t x, y, wide;
    };
    std::array<Stroke, std::size_t{Letter::kRows} * (Letter::kWide + 1) / 2> all{};
    std::size_t count = 0;
    int width = 0;
};

Strokes strokes_of(char32_t sign) {
    const Letter letter = letter_of(sign);
    Strokes out;
    out.width = letter.width;
    for (int row = 0; row < Letter::kRows; ++row) {
        const auto dark = [&](int column) { return column < Letter::kWide && (letter.columns[static_cast<std::size_t>(column)] >> row & 1) != 0; };
        for (int column = 0; column < Letter::kWide; ++column) {
            if (!dark(column)) {
                continue;
            }
            const int from = column;
            while (dark(column + 1)) {
                ++column;
            }
            out.all[out.count++] = {static_cast<std::int8_t>(from - letter.first), static_cast<std::int8_t>(row - Letter::kAbove), static_cast<std::int8_t>(column + 1 - from)};
        }
    }
    return out;
}

// The usual letters are worked out once, for a screen full of text is drawn anew in every picture. The others go through `rare`.
const Strokes& strokes_of(char32_t sign, Strokes& rare) {
    static const std::array<Strokes, 128> usual = [] {
        std::array<Strokes, 128> out;
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = strokes_of(static_cast<char32_t>(i));
        }
        return out;
    }();
    return sign < usual.size() ? usual[sign] : rare = strokes_of(sign);
}

}  // namespace

void Flat::box(int x, int y, int width, int height, Colour colour) {
    if (width > 0 && height > 0 && colour.opacity > 0) {
        boxes_.push_back({short_of(x), short_of(y), short_of(width), short_of(height), colour});
    }
}

void Flat::frame(int x, int y, int width, int height, int thick, Colour colour) {
    box(x, y, width, thick, colour);
    box(x, y + height - thick, width, thick, colour);
    box(x, y + thick, thick, height - 2 * thick, colour);
    box(x + width - thick, y + thick, thick, height - 2 * thick, colour);
}

void Flat::text(int x, int y, int size, std::string_view text, Colour colour, bool shadow) {
    if (shadow) {
        // The whole shadow first: no letter may lie under the shadow of its neighbour.
        this->text(x + size, y + size, size, text, {kShadow.red, kShadow.green, kShadow.blue, static_cast<std::uint8_t>(kShadow.opacity * colour.opacity / 255)}, false);
    }
    Strokes rare;
    int at = x;
    while (!text.empty()) {
        const char32_t sign = take_sign(text);
        if (sign == U'\n') {
            at = x;
            y += kLineStep * size;
            continue;
        }
        const Strokes& letter = strokes_of(sign, rare);
        for (const Strokes::Stroke& stroke : std::span(letter.all).first(letter.count)) {
            box(at + stroke.x * size, y + stroke.y * size, stroke.wide * size, size, colour);
        }
        at += (letter.width + 1) * size;
    }
}

int text_width(std::string_view text, int size) {
    Strokes rare;
    int longest = 0, width = 0;
    while (!text.empty()) {
        const char32_t sign = take_sign(text);
        width = sign == U'\n' ? 0 : width + strokes_of(sign, rare).width + 1;
        longest = std::max(longest, width - 1);  // no gap after the last letter
    }
    return longest * size;
}

int text_height(std::string_view text, int size) { return (static_cast<int>(std::ranges::count(text, '\n')) * kLineStep + Letter::kHigh) * size; }

void paint(std::span<const FlatBox> boxes, std::span<std::uint8_t> rgb, int width, int height) {
    for (const FlatBox& box : boxes) {
        const std::array<std::uint8_t, 3> colour{box.colour.red, box.colour.green, box.colour.blue};
        const float share = static_cast<float>(box.colour.opacity) / 255;
        for (int y = std::max<int>(0, box.y); y < std::min(height, box.y + box.height); ++y) {
            for (int x = std::max<int>(0, box.x); x < std::min(width, box.x + box.width); ++x) {
                std::uint8_t* const pixel = &rgb[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 3];
                for (std::size_t i = 0; i < 3; ++i) {
                    pixel[i] = static_cast<std::uint8_t>(std::lround(static_cast<float>(pixel[i]) * (1 - share) + static_cast<float>(colour[i]) * share));
                }
            }
        }
    }
}

}  // namespace engine
