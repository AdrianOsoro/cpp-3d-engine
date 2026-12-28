// Lettering in blocks for shop fronts: a small face of 3 by 5 and a large one of 5 by 7, one block between letters.
#pragma once

#include <cstdint>
#include <string_view>

#include "metro/kit.hpp"

namespace shops {

enum class Face : std::uint8_t { small, large };

int width_of(std::string_view words, Face face);
constexpr int height_of(Face face) { return face == Face::small ? 5 : 7; }
// Read from the front of the kit; (u, h) is the lower left, seen from there. Capitals, digits, space, and - ' & .
void write(const metro::Kit& kit, int u, int h, int v, std::string_view words, Face face, std::string_view block);
// A board of `ground` one block thick at v with the words in the middle, and a margin of one block all round.
void board(const metro::Kit& kit, int middle, int h, int v, std::string_view words, Face face, std::string_view ground, std::string_view paint, int more = 0);
// Letters painted on the ground, to be read by someone who walks in from the front.
void write_flat(const metro::Kit& kit, int u, int v, std::string_view words, std::string_view block);

}  // namespace shops
