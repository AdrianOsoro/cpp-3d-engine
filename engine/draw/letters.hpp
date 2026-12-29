// Plain letters of 5 x 7 points as a small picture, for numbers in a corner while a game is being made.
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace engine {

struct Lettering {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;  // white on nearly black, row by row from the top
};
// Lines end with '\n'. What is not a plain ASCII letter becomes a question mark.
Lettering letter(std::string_view lines);

}  // namespace engine
