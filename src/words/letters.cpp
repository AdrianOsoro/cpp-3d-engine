#include "words/letters.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace {

constexpr int kSpace = 2;

struct Letter {
    char of;
    std::array<std::string_view, kLetterHeight> rows;  // from the top; all the same length
};

constexpr std::array kLetters{
    Letter{'A', {" # ", "# #", "###", "# #", "# #"}},
    Letter{'B', {"## ", "# #", "## ", "# #", "## "}},
    Letter{'C', {" ##", "#  ", "#  ", "#  ", " ##"}},
    Letter{'D', {"## ", "# #", "# #", "# #", "## "}},
    Letter{'E', {"###", "#  ", "## ", "#  ", "###"}},
    Letter{'F', {"###", "#  ", "## ", "#  ", "#  "}},
    Letter{'G', {" ###", "#   ", "# ##", "#  #", " ###"}},
    Letter{'H', {"# #", "# #", "###", "# #", "# #"}},
    Letter{'I', {"#", "#", "#", "#", "#"}},
    Letter{'J', {"  #", "  #", "  #", "# #", " # "}},
    Letter{'K', {"# #", "# #", "## ", "# #", "# #"}},
    Letter{'L', {"#  ", "#  ", "#  ", "#  ", "###"}},
    Letter{'M', {"#   #", "## ##", "# # #", "#   #", "#   #"}},
    Letter{'N', {"#  #", "## #", "# ##", "#  #", "#  #"}},
    Letter{'O', {"###", "# #", "# #", "# #", "###"}},
    Letter{'P', {"###", "# #", "###", "#  ", "#  "}},
    Letter{'Q', {"####", "#  #", "#  #", "# ##", "####"}},
    Letter{'R', {"## ", "# #", "## ", "# #", "# #"}},
    Letter{'S', {"###", "#  ", "###", "  #", "###"}},
    Letter{'T', {"###", " # ", " # ", " # ", " # "}},
    Letter{'U', {"# #", "# #", "# #", "# #", "###"}},
    Letter{'V', {"# #", "# #", "# #", "# #", " # "}},
    Letter{'W', {"#   #", "#   #", "# # #", "## ##", "#   #"}},
    Letter{'X', {"# #", "# #", " # ", "# #", "# #"}},
    Letter{'Y', {"# #", "# #", " # ", " # ", " # "}},
    Letter{'Z', {"###", "  #", " # ", "#  ", "###"}},
    Letter{'0', {"###", "# #", "# #", "# #", "###"}},
    Letter{'1', {"## ", " # ", " # ", " # ", "###"}},
    Letter{'2', {"###", "  #", "###", "#  ", "###"}},
    Letter{'3', {"###", "  #", " ##", "  #", "###"}},
    Letter{'4', {"# #", "# #", "###", "  #", "  #"}},
    Letter{'5', {"###", "#  ", "###", "  #", "###"}},
    Letter{'6', {"###", "#  ", "###", "# #", "###"}},
    Letter{'7', {"###", "  #", "  #", " # ", " # "}},
    Letter{'8', {"###", "# #", "###", "# #", "###"}},
    Letter{'9', {"###", "# #", "###", "  #", "###"}},
    Letter{'-', {"  ", "  ", "##", "  ", "  "}},
    Letter{'.', {" ", " ", " ", " ", "#"}},
    Letter{'!', {"#", "#", "#", " ", "#"}},
    Letter{'\'', {"#", "#", " ", " ", " "}},
    Letter{'&', {" #  ", "# # ", " #  ", "# ##", " ## "}},
    Letter{'+', {"   ", " # ", "###", " # ", "   "}},
};

const Letter* shape_of(char c) {
    const char wanted = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const auto found = std::ranges::find(kLetters, wanted, &Letter::of);
    return found == kLetters.end() ? nullptr : &*found;
}

int width_of(char c) {
    const Letter* letter = shape_of(c);
    return letter == nullptr ? kSpace : static_cast<int>(letter->rows[0].size());
}

using Drawing = std::array<std::string_view, kPictureSize>;
constexpr std::array<Drawing, 21> kPictures{{
    {"   #   ", "  ###  ", " ##### ", "   #   ", "   #   ", "   #   ", "   #   "},  // ahead
    {"  #    ", " ##    ", "#######", " ##   #", "  #   #", "      #", "      #"},  // left
    {"    #  ", "    ## ", "#######", "#   ## ", "#   #  ", "#      ", "#      "},  // right
    {" ####  ", " #   # ", " #   # ", " ####  ", " #     ", " #     ", " #     "},  // parking
    {"####   ", "#  # # ", "#  #  #", "#### ##", "####  #", "####  #", "###### "},  // fuel
    {"# # # #", "# # # #", "##### #", " ###  #", "  #   #", "  #   #", "  #   #"},  // food
    {"       ", "#      ", "# ##   ", "#######", "#######", "#     #", "#     #"},  // bed
    {" ##### ", "#######", "#  #  #", "#######", "# ### #", "#######", " #   # "},  // train
    {"   #   ", "   #   ", "  ###  ", "#######", "   #   ", "   #   ", "  ###  "},  // plane
    {"   #   ", "   ##  ", "   ### ", "   #   ", "#######", " ##### ", "  ###  "},  // ship
    {"   #   ", "   #   ", "  ###  ", "  # #  ", " ## ## ", " #   # ", "##   ##"},  // tent
    {"# # # #", "#######", " ##### ", " ##### ", " ## ## ", " #   # ", " #   # "},  // castle
    {"   #   ", "  ###  ", " ##### ", "  ###  ", " ##### ", "#######", "   #   "},  // tree
    {"  ###  ", " ##### ", "#######", "   #   ", "   #   ", "   #   ", "#######"},  // beach
    {"   ##  ", "   ##  ", "  ###  ", " # ### ", "   #   ", "  # #  ", " #   # "},  // walker
    {"  ##   ", "   #  #", "   ####", " # # # ", "# ### #", "#  #  #", " #   # "},  // bicycle
    {"#     #", "#######", " ##### ", " # # # ", " ##### ", "  ###  ", "  ###  "},  // cow
    {"   #   ", "   #   ", "   #   ", "   #   ", "   #   ", "       ", "   #   "},  // warning
    {"  ###  ", " ##### ", "#######", "#     #", "#######", " ##### ", "  ###  "},  // no entry
    {"#     #", "#     #", "#     #", "#######", "#     #", "#     #", "#     #"},  // hospital
    {"  ###  ", " #   # ", "#  #  #", "# ### #", "#  #  #", " #   # ", "  ###  "},  // ball
}};

}  // namespace

int letters_width(std::string_view text) {
    int width = 0;
    for (const char c : text) {
        width += width_of(c) + 1;
    }
    return std::max(0, width - 1);
}

int big_letters(World& world, int x, int y, int z, Dir faces, std::string_view text, const Mix& ink) {
    const Dir along = right_of_reader(faces);
    int pen = 0;
    for (const char c : text) {
        if (const Letter* letter = shape_of(c)) {
            for (int row = 0; row < kLetterHeight; ++row) {
                const std::string_view strokes = letter->rows[static_cast<std::size_t>(row)];
                for (std::size_t column = 0; column < strokes.size(); ++column) {
                    if (strokes[column] == '#') {
                        const int at = pen + static_cast<int>(column);
                        const int bx = x + dx(along) * at, by = y + kLetterHeight - 1 - row, bz = z + dz(along) * at;
                        world.set(bx, by, bz, ink.at(bx, by, bz));
                    }
                }
            }
        }
        pen += width_of(c) + 1;
    }
    return std::max(0, pen - 1);
}

bool has_stroke(char letter, double across, double down) {
    const Letter* shape = shape_of(letter);
    if (shape == nullptr || across < 0 || across >= 1 || down < 0 || down >= 1) {
        return false;
    }
    const std::string_view row = shape->rows[static_cast<std::size_t>(down * kLetterHeight)];
    return row[static_cast<std::size_t>(across * static_cast<double>(row.size()))] == '#';
}

void letter_board(World& world, int x, int y, int z, Dir faces, std::string_view text, const BoardLook& look) {
    const Dir along = right_of_reader(faces);
    const int width = letters_width(text) + 2 * look.margin;
    const int left = -(width / 2);
    for (int i = 0; i < width; ++i) {
        for (int h = 0; h < kLetterHeight + 2 * look.margin; ++h) {
            const int bx = x + dx(along) * (left + i), bz = z + dz(along) * (left + i);
            world.set(bx, y + h, bz, look.board.at(bx, y + h, bz));
        }
    }
    const int start = left + look.margin;
    big_letters(world, x + dx(along) * start + dx(faces), y + look.margin, z + dz(along) * start + dz(faces), faces, text, look.ink);
}

void pictogram(World& world, int x, int y, int z, Dir faces, Picture picture, const Mix& ink) {
    const Dir along = right_of_reader(faces);
    const Drawing& drawing = kPictures[static_cast<std::size_t>(picture)];
    for (int row = 0; row < kPictureSize; ++row) {
        for (int column = 0; column < kPictureSize; ++column) {
            if (drawing[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] == '#') {
                const int bx = x + dx(along) * column, by = y + kPictureSize - 1 - row, bz = z + dz(along) * column;
                world.set(bx, by, bz, ink.at(bx, by, bz));
            }
        }
    }
}
