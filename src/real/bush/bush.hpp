// The country outside the towns: its ground, its plants and its bare rock, by the landscape that each place has.
#pragma once

#include "real/bush/growth.hpp"
#include "real/bush/landscapes.hpp"
#include "real/ground.hpp"

namespace real::bush {

// The height files know a cliff only as a slope some fifty metres long. Where the sea has cut the land off straight, the land
// keeps its height to the edge. survey() asks for it once the land is smoothed; ground beside ways stays as it is.
void raise_cliffs(Survey& survey);
// Draws the drop of the map's waterfalls and of the Organ Pipes together; called right after it.
void sharpen_falls(Survey& survey);
// 0 where banks climb gently from the water, 1 where a cliff may stand in it.
double steep_beside_water(const Survey& survey, int x, int z);

class Bush {
public:
    explicit Bush(const Ground& ground);
    // Whether this builds here, and nobody else: green ground of the open country, away from houses and gardens.
    bool wild(int x, int z) const { return kind_.has(x, z) && kind_.at(x, z) != 0; }
    Landscape landscape_of(int x, int z) const { return static_cast<Landscape>(kind_.at(x, z) - 1); }  // only where it is wild
    // The surface with grass, ferns and heath, rock where the land falls steeply, and the floor of the sea. After lay_areas().
    void lay(World& world) const;
    // Trees, tall shrubs, boulders and fallen trunks. Before plant_trees(), which cuts branches back over roads.
    void plant(World& world) const;

private:
    enum class Land : std::uint8_t { none, woods, bush, scrub, open, field, wet, sand, rock, pines };  // what the map says grows here
    Land land_at(int x, int z) const;
    void surface(World& world) const;
    void faces(World& world) const;
    void weather_cliffs(World& world) const;
    void sea_floor(World& world) const;
    // rocks.cpp: how far bare rock stands out of the ground here, in blocks
    static constexpr double kLedges = 330;  // metres: the sandstone ranges' foot
    int stone_at(int x, int z, Rock rock) const;
    void rocks(World& world, const RockFace& face) const;
    void lava_columns(World& world) const;
    // country.cpp: what people have put into the landscape
    struct Paddock {
        int x = 0, z = 0;        // its number
        double to_edge = 0;      // blocks to the nearest line between two paddocks
        bool along_x = false;    // that line runs along x
        int line = 0;            // its number
        double along = 0;        // where on the line
    };
    static Paddock paddock_at(int x, int z);
    enum class Border : std::uint8_t { none, wall, cypress };
    Border border_of(const Paddock& paddock, Landscape landscape) const;
    void pink_lakes(World& world) const;
    void paddock_walls(World& world) const;
    void snow_poles(World& world) const;
    void waterfalls(World& world) const;
    void rock_platforms(World& world) const;
    void mountain_huts(World& world) const;
    bool at_hut(int x, int z) const;  // room that trees leave

    const Ground& g_;
    const Survey& s_;
    Landscapes landscapes_;
    Field<std::uint8_t> kind_;  // the landscape and one more; 0: not wild
    Field<float> house_;        // blocks to the nearest building
    Rock rock_;                 // the region's
    std::vector<Metres> huts_;  // of the map's huts that no building stands for
    Field<std::uint8_t> stone_; // stone_at of each column
};

}  // namespace real::bush
