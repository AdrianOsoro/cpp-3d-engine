// What engine_view_model is told on its command line.
#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>

#include "engine/tools/view_model/viewed.hpp"

namespace viewer {

struct Options {
    std::filesystem::path file, picture;  // no picture: a window
    int width = 1280, height = 800;
    From from;
    double hour = 14;
    bool smooth = true, bare = false, whole = false, careful = false;
    Materials materials = Materials::point_by_point;
    std::size_t movement = 0;  // counted from 0, unlike on the command line
    double second = 0;         // of that movement, where it stands still
    std::optional<double> close_after;
};
extern const std::string_view kUsage;

// Nothing if no file is named or help is asked for. Throws std::invalid_argument, saying which word is wrong and what belongs there.
std::optional<Options> options_of(std::span<char* const> words);

}  // namespace viewer
