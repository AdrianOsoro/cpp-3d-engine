// Short books for lecterns: tales, notes and local history, with invented people and the names of the places around.
#pragma once

#include <cstdint>
#include <string_view>

#include "core/world.hpp"

inline constexpr int kStories = 12;
// `town` is woven into the text. The same place always gets the same book.
Book story(std::uint64_t place, std::string_view town);
// The history of a town, for its square or its library.
Book town_history(std::uint64_t place, std::string_view town);

// Gives a book to every lectern, and a friendly line to every sign, that nobody wrote on yet. Run it last, before connect_blocks. `seed` is Atlas::seed().
void fill_blanks(World& world, std::uint64_t seed, std::string_view town);
