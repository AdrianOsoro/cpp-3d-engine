#include "render/writing.hpp"

#include <algorithm>
#include <string_view>

#include "words/letters.hpp"
#include "words/signs.hpp"

bool is_ink(const SignSide& side, double across, double down) {
    constexpr double kBoardWidth = 96, kLineHeight = 10, kInkHeight = 7, kTop = 4;  // in the game's pixels
    constexpr double kBoardHeight = 48;
    const double y = down * kBoardHeight - kTop;
    const int row = static_cast<int>(y / kLineHeight);
    if (y < 0 || row >= static_cast<int>(side.lines.size())) {
        return false;
    }
    const std::string_view line = side.lines[static_cast<std::size_t>(row)];
    double x = across * kBoardWidth - (kBoardWidth - text_width(line)) / 2.0;
    if (x < 0) {
        return false;
    }
    for (std::size_t i = 0; i < line.size(); ++i) {
        const int width = text_width(line.substr(i, 1));
        if (x < width) {
            // Letters of several bytes, such as arrows, are drawn as a block.
            const bool other = (static_cast<unsigned char>(line[i]) & 0x80) != 0;
            const double down_letter = (y - row * kLineHeight) / kInkHeight, across_letter = x / std::max(1, width - 1);
            return down_letter < 1 && across_letter < 1 && (other || has_stroke(line[i], across_letter, down_letter));
        }
        x -= width;
    }
    return false;
}

Colour ink_colour(Dye dye) {
    static constexpr std::array<Colour, kDyes> kInks{{{1.1f, 1.1f, 1.1f}, {1, 0.4f, 0.05f}, {0.7f, 0.1f, 0.6f}, {0.2f, 0.5f, 0.9f}, {1.1f, 0.8f, 0.1f}, {0.3f, 0.7f, 0.05f}, {1, 0.4f, 0.5f}, {0.06f, 0.06f, 0.07f},
                                                      {0.3f, 0.3f, 0.3f}, {0.02f, 0.35f, 0.4f}, {0.25f, 0.05f, 0.5f}, {0.04f, 0.06f, 0.4f}, {0.2f, 0.08f, 0.02f}, {0.1f, 0.2f, 0.01f}, {0.5f, 0.02f, 0.02f}, {0.005f, 0.005f, 0.005f}}};
    return kInks[static_cast<std::size_t>(dye)];
}
