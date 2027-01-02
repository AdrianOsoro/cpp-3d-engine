// What engine_smooth_street is told on its command line, and the places from which the street is worth a look.
#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "engine/base/maths.hpp"

namespace street {

struct Look {
    engine::Place from, to;    // as in map_cut.hpp; heights above the sea, and the street lies 7 to 10 metres over it
    float degrees = 60;        // that one sees from left to right
    double hour = 15;
    bool wet = false;
};
struct NamedLook {
    std::string_view name, what;
    Look look;
};
std::span<const NamedLook> named_looks();

struct Options {
    Look look;
    std::filesystem::path data, cut, materials, people, cars, picture, folder;  // neither a picture nor a folder for several: a window
    int width = 1920, height = 1200;
    bool cut_anew = false, smooth = true, careful = false, count = false;
    int times = 0;  // so many pictures are timed
};
std::string usage();
// Nothing if help is asked for. Throws std::invalid_argument, saying which word is wrong. `project`: where data/ and build/ lie, unless they are named.
std::optional<Options> options_of(std::span<char* const> words, const std::filesystem::path& project);

}  // namespace street
