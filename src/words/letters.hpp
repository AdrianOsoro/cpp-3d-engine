// Lettering made of blocks, for signs that must be read from far away, and pictures for road signs.
#pragma once

#include <cstdint>
#include <string_view>

#include "core/world.hpp"

// Capital letters, digits and a little punctuation, five blocks high and one to five wide, with one block between letters.
// Small letters are drawn as capitals; characters without a shape as a space.
inline constexpr int kLetterHeight = 5;
int letters_width(std::string_view text);

// (x, y, z) is the lower left corner as the reader sees it, and `faces` the side the reader stands on. Only the strokes are
// set, so put a board behind them first, or let them stand free on a roof. Returns the width.
int big_letters(World& world, int x, int y, int z, Dir faces, std::string_view text, const Mix& ink);

// Whether a letter's shape has a stroke at this place: across and down from its upper left, each from 0 up to 1.
bool has_stroke(char letter, double across, double down);

// A board with one row of letters in its middle: `margin` blocks of board show on every side. (x, y, z) is the middle of
// its lower edge; the letters lie one block in front of the board.
struct BoardLook {
    Mix board;
    Mix ink;
    int margin = 1;
};
void letter_board(World& world, int x, int y, int z, Dir faces, std::string_view text, const BoardLook& look);

enum class Picture : std::uint8_t {
    ahead, left, right, parking, fuel, food, bed, train, plane, ship, tent, castle, tree, beach, walker, bicycle, cow, warning, no_entry, hospital, ball
};
inline constexpr int kPictureSize = 7;  // blocks each way
// Placed like big_letters.
void pictogram(World& world, int x, int y, int z, Dir faces, Picture picture, const Mix& ink);

// The reader's right when they look at something that faces this way.
constexpr Dir right_of_reader(Dir faces) { return turn(faces, -1); }
