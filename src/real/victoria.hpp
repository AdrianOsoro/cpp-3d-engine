// The rough outline of Victoria with room round it: what is read from a map of all Australia. North of the Murray it takes in
// about 30 km, so that everything that reaches over the border is whole; in the south the islands of Bass Strait's north.
#pragma once

#include "real/shapes.hpp"

namespace real {
inline Line around_victoria() {  // longitude and minus latitude, as inside() counts
    return {{140.5, 33.6}, {142.4, 33.7}, {143.6, 34.2}, {144.3, 35.1}, {145.2, 35.4}, {146.5, 35.5}, {147.6, 35.5}, {148.5, 35.8},
            {148.8, 36.5}, {150.4, 37.1}, {150.6, 38.2}, {147.4, 39.7}, {143.0, 39.5}, {140.5, 38.7}};
}
}  // namespace real
