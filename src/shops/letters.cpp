#include "shops/letters.hpp"

#include <algorithm>
#include <array>

namespace shops {

namespace {

// Rows from the top down.
template <std::size_t Rows>
struct Glyph {
    char of;
    std::array<std::string_view, Rows> rows;
};

constexpr std::array kSmall{
    Glyph<5>{'A', {".#.", "#.#", "###", "#.#", "#.#"}},
    Glyph<5>{'B', {"##.", "#.#", "##.", "#.#", "##."}},
    Glyph<5>{'C', {"###", "#..", "#..", "#..", "###"}},
    Glyph<5>{'D', {"##.", "#.#", "#.#", "#.#", "##."}},
    Glyph<5>{'E', {"###", "#..", "##.", "#..", "###"}},
    Glyph<5>{'F', {"###", "#..", "##.", "#..", "#.."}},
    Glyph<5>{'G', {"###", "#..", "#.#", "#.#", "###"}},
    Glyph<5>{'H', {"#.#", "#.#", "###", "#.#", "#.#"}},
    Glyph<5>{'I', {"###", ".#.", ".#.", ".#.", "###"}},
    Glyph<5>{'J', {"..#", "..#", "..#", "#.#", "###"}},
    Glyph<5>{'K', {"#.#", "#.#", "##.", "#.#", "#.#"}},
    Glyph<5>{'L', {"#..", "#..", "#..", "#..", "###"}},
    Glyph<5>{'M', {"#.#", "###", "###", "#.#", "#.#"}},
    Glyph<5>{'N', {"##.", "#.#", "#.#", "#.#", "#.#"}},
    Glyph<5>{'O', {"###", "#.#", "#.#", "#.#", "###"}},
    Glyph<5>{'P', {"###", "#.#", "###", "#..", "#.."}},
    Glyph<5>{'Q', {"###", "#.#", "#.#", "###", "..#"}},
    Glyph<5>{'R', {"###", "#.#", "##.", "#.#", "#.#"}},
    Glyph<5>{'S', {"###", "#..", "###", "..#", "###"}},
    Glyph<5>{'T', {"###", ".#.", ".#.", ".#.", ".#."}},
    Glyph<5>{'U', {"#.#", "#.#", "#.#", "#.#", "###"}},
    Glyph<5>{'V', {"#.#", "#.#", "#.#", "#.#", ".#."}},
    Glyph<5>{'W', {"#.#", "#.#", "###", "###", "#.#"}},
    Glyph<5>{'X', {"#.#", "#.#", ".#.", "#.#", "#.#"}},
    Glyph<5>{'Y', {"#.#", "#.#", ".#.", ".#.", ".#."}},
    Glyph<5>{'Z', {"###", "..#", ".#.", "#..", "###"}},
    Glyph<5>{'0', {"###", "#.#", "#.#", "#.#", "###"}},
    Glyph<5>{'1', {".#.", "##.", ".#.", ".#.", "###"}},
    Glyph<5>{'2', {"###", "..#", "###", "#..", "###"}},
    Glyph<5>{'3', {"###", "..#", "###", "..#", "###"}},
    Glyph<5>{'4', {"#.#", "#.#", "###", "..#", "..#"}},
    Glyph<5>{'5', {"###", "#..", "###", "..#", "###"}},
    Glyph<5>{'6', {"###", "#..", "###", "#.#", "###"}},
    Glyph<5>{'7', {"###", "..#", ".#.", ".#.", ".#."}},
    Glyph<5>{'8', {"###", "#.#", "###", "#.#", "###"}},
    Glyph<5>{'9', {"###", "#.#", "###", "..#", "###"}},
    Glyph<5>{'-', {"...", "...", "###", "...", "..."}},
    Glyph<5>{'\'', {".#.", ".#.", "...", "...", "..."}},
    Glyph<5>{'&', {"##.", "##.", ".##", "#.#", "###"}},
    Glyph<5>{'.', {"...", "...", "...", "...", ".#."}}};
constexpr std::array kLarge{
    Glyph<7>{'A', {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
    Glyph<7>{'B', {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}},
    Glyph<7>{'C', {".####", "#....", "#....", "#....", "#....", "#....", ".####"}},
    Glyph<7>{'D', {"####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."}},
    Glyph<7>{'E', {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
    Glyph<7>{'F', {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}},
    Glyph<7>{'G', {".####", "#....", "#....", "#..##", "#...#", "#...#", ".####"}},
    Glyph<7>{'H', {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
    Glyph<7>{'I', {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "#####"}},
    Glyph<7>{'J', {"....#", "....#", "....#", "....#", "#...#", "#...#", ".###."}},
    Glyph<7>{'K', {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"}},
    Glyph<7>{'L', {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}},
    Glyph<7>{'M', {"#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"}},
    Glyph<7>{'N', {"#...#", "##..#", "#.#.#", "#.#.#", "#..##", "#...#", "#...#"}},
    Glyph<7>{'O', {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
    Glyph<7>{'P', {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."}},
    Glyph<7>{'Q', {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"}},
    Glyph<7>{'R', {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}},
    Glyph<7>{'S', {".####", "#....", "#....", ".###.", "....#", "....#", "####."}},
    Glyph<7>{'T', {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
    Glyph<7>{'U', {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
    Glyph<7>{'V', {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."}},
    Glyph<7>{'W', {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"}},
    Glyph<7>{'X', {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}},
    Glyph<7>{'Y', {"#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."}},
    Glyph<7>{'Z', {"#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"}},
    Glyph<7>{'-', {".....", ".....", ".....", ".###.", ".....", ".....", "....."}},
    Glyph<7>{'\'', {"..#..", "..#..", ".....", ".....", ".....", ".....", "....."}},
    Glyph<7>{'&', {".##..", "#..#.", "#..#.", ".##..", "#.#.#", "#..#.", ".##.#"}},
    Glyph<7>{'.', {".....", ".....", ".....", ".....", ".....", ".....", "..#.."}}};

template <typename Glyphs, typename Dot>
void each_dot(const Glyphs& glyphs, std::string_view words, int wide, Dot dot) {
    int left = 0;
    for (const char letter : words) {
        const auto glyph = std::ranges::find_if(glyphs, [&](const auto& g) { return g.of == letter; });
        if (glyph != glyphs.end()) {
            const int rows = static_cast<int>(glyph->rows.size());
            for (int row = 0; row < rows; ++row) {
                for (int column = 0; column < wide; ++column) {
                    if (glyph->rows[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] == '#') {
                        dot(left + column, rows - 1 - row);
                    }
                }
            }
        }
        left += wide + 1;
    }
}

// A mirrored kit still reads from left to right.
bool is_mirrored(const metro::Kit& kit) {
    const Dir right = kit.dir(Side::back);
    return kit.x(1, 0) - kit.x(0, 0) != dx(turn(right, 1)) || kit.z(1, 0) - kit.z(0, 0) != dz(turn(right, 1));
}

}  // namespace

int width_of(std::string_view words, Face face) { return static_cast<int>(words.size()) * (face == Face::small ? 4 : 6) - 1; }

void write(const metro::Kit& kit, int u, int h, int v, std::string_view words, Face face, std::string_view block) {
    const BlockId paint = kit.id(block);
    const int length = width_of(words, face);
    const bool mirrored = is_mirrored(kit);
    const auto dot = [&](int across, int up) { kit.put(mirrored ? u + length - 1 - across : u + across, h + up, v, paint); };
    if (face == Face::small) {
        each_dot(kSmall, words, 3, dot);
    } else {
        each_dot(kLarge, words, 5, dot);
    }
}

void board(const metro::Kit& kit, int middle, int h, int v, std::string_view words, Face face, std::string_view ground, std::string_view paint, int more) {
    const int length = width_of(words, face), left = middle - length / 2;
    kit.box(left - 1 - more, h, v, left + length + more, h + height_of(face) + 1, v, ground);
    write(kit, left, h + 1, v, words, face, paint);
}

void write_flat(const metro::Kit& kit, int u, int v, std::string_view words, std::string_view block) {
    const BlockId paint = kit.id(block);
    const int length = width_of(words, Face::small);
    const bool mirrored = is_mirrored(kit);
    each_dot(kSmall, words, 3, [&](int across, int up) { kit.put(mirrored ? u + length - 1 - across : u + across, 0, v + up, paint); });
}

}  // namespace shops
