// Ground after rain. Asphalt: stones, damp and dry spots, and puddles that mirror. Where water stands it is smooth and level, and what is wet is darker.
#pragma once

#include "engine/view/coverings.hpp"

namespace lab {

inline constexpr float kWetRoadMetres = 12;  // so wide and high is the picture. The road's middle line lies in its middle, along it
inline constexpr float kWetRoadHalf = 4.2F;  // where the gutters are: water stands there
engine::Covering make_wet_road();

inline constexpr float kWetPavingMetres = 6;  // its upper edge lies at the kerb: so dirt gathers before the houses, and water at the kerb
engine::Covering make_wet_paving();           // slabs of blue-grey stone, some sunk, with old chewing gum

}  // namespace lab
