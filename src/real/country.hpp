// What makes a building away from Melbourne look as it does in the country: shops with verandahs along the main street, hotels
// with balconies on the corner, boarded houses with iron roofs, silos and water towers.
#pragma once

#include <functional>
#include <vector>

#include "real/site.hpp"

namespace real::built {

bool in_country(double x, double z);
// Changes the look that look_of gave. `trades` are the shops in it, `sure` says which places both regions of a border know.
void dress_country(Job& job, const std::vector<Unit>& trades, const std::function<bool(int, int)>& sure);
bool build_country(Job& job);  // true if nothing more is to be built: silos, tanks
// Balconies, front verandahs and iron roofs. True for a shop, a hotel or a hall that has no garden.
bool crown_country(Job& job);
void crown_store(Job& job);  // stores.cpp: porch, trolleys and a band of colour for a big modern shop
// The same pieces for landmarks. `street`: how near the roadway the verandah may come, metres.
void iron_roof(Job& job);
void front_verandah(Job& job, float street = 2);
// The footpath reaches the shops, and behind them lies a yard instead of a lawn.
void pave_towns(World& world, const Tile& tile, const Field& field, const std::vector<Shape>& shops);

}  // namespace real::built
