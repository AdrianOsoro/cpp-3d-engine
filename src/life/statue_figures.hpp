// The figures of the statues that are too fine for blocks. The plinth and its plaque are blocks and belong to the city
// (src/real/landmarks/statues.cpp); the figures on it are models that are shown only while somebody is near.
//
// Only old public works out of copyright are shaped after the original.
#pragma once

#include <span>
#include <string_view>
#include <vector>

#include "life/orders.hpp"

struct StatueFigure {
    std::string_view name;    // a part of the name in config/statues.csv
    double lift;              // how high its feet are above the ground: the plinth
    std::string_view model;   // its models are called this, with a number behind it
    int models;               // a model has at most 64 pieces
};
std::span<const StatueFigure> statue_figures();
// All of them, in the same order. make_fleet() puts them after its own.
std::vector<Model> statue_models();
