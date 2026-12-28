// The country outside the towns: its ground, its plants and its bare rock, by the landscape that each place has.
#pragma once

#include "real/bush/landscapes.hpp"
#include "real/ground.hpp"

namespace real::bush {

// The height files know a cliff only as a slope some fifty metres long. Where the sea has cut the land off straight, the land
// keeps its height to the edge. survey() asks for it once the land is smoothed; ground beside ways stays as it is.
void raise_cliffs(Survey& survey);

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
    enum class Land : std::uint8_t { none, woods, bush, scrub, open, field, wet, sand, rock };  // what the map says grows here
    Land land_at(int x, int z) const;
    void surface(World& world) const;
    void faces(World& world) const;
    void weather_cliffs(World& world) const;
    void sea_floor(World& world) const;

    const Ground& g_;
    const Survey& s_;
    Landscapes landscapes_;
    Field<std::uint8_t> kind_;  // the landscape and one more; 0: not wild
    Field<float> house_;        // blocks to the nearest building
};

}  // namespace real::bush
