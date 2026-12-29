// Shows the figures of statues to whoever is near them. See statue_figures.hpp.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "life/part.hpp"

class Statues : public Part {
public:
    // Where the statues are comes from the table that statues_test writes: config/statues.csv. Without it there are none.
    explicit Statues(const std::filesystem::path& table);
    const char* name() const override { return "statues"; }
    void step(Scene& scene) override;
    std::string summary() const override;

    static constexpr double kShow = 72, kHide = 84;
    static constexpr int kMostStatues = 6, kMostPieces = 300;  // near one player

private:
    struct Stand {
        std::string name;
        Spot at;
        float yaw = 0;
        std::string_view model;
        int models = 0;
        ThingId id = 0;    // the first of `models`; 0 while it is not shown
        double again = 0;  // when to try once more, after the server lost it
    };
    std::vector<Stand> stands_;
};
