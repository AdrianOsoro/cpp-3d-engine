// What the command line of engine_play says; its words are explained in play.cpp.
#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "engine/platform/screen.hpp"

namespace tools {

struct Options {
    bool is_test() const { return !test.empty(); }

    std::filesystem::path folder = std::filesystem::path(PROJECT_DIR) / "build/regions", traces = std::filesystem::path(PROJECT_DIR) / "build/traces";
    std::filesystem::path logs;  // empty: the player's folder, or none in a test
    std::vector<double> from{24.5, 13.7, -35.5, -60, 24, 20};  // the crossing before Flinders Street Station
    std::optional<double> view, sharp;  // instead of what the settings say, for this time. A share of 0 is automatic
    double memory = 1000;
    engine::Enlarge enlarge = engine::Enlarge::fsr1;
    std::optional<std::string> shadows;  // as view and sharp; a word as in Settings::shadows
    std::optional<int> smooth;  // samples; none: as AppRules has it
    bool smooth_over_time = true;  // the soft shade and the mirrors need it. --smooth SAMPLES turns all three off
    bool through_walls = false, borders = false;
    std::optional<std::size_t> creatures;
    std::vector<double> test;  // seconds, width, height
    std::optional<double> most_requests;
    std::vector<double> route;
    std::filesystem::path picture, settings;
    std::filesystem::path worlds, list;
    std::filesystem::path record, replay;  // see recorded.hpp
};

Options read_options(int argc, char** argv);  // throws std::invalid_argument

}  // namespace tools
