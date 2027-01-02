// Flinders Street Station (J. Fawcett and H. P. C. Ashworth, 1910). Where its walls stand, how high they are, and where each dome sits was measured; how the fronts are divided was
// read off free photographs and set to those measures.
#pragma once

#include "engine/tools/smooth_street/land.hpp"
#include "engine/tools/smooth_street/trim.hpp"

namespace street {

inline constexpr double kStationLevel = 8.0;   // the footpath before the arch, above the sea: all heights of its fronts count from here
inline constexpr double kStationRoof = 27.0;   // measured
inline constexpr std::int64_t kStation = 804817;

void build_entrance(Solid& to);      // the front under the great dome, its two wings, and the hall behind the arch
Vec3 on_steps(float along, int step);  // of its eight steps: 3.8 to 12.9 metres along the front, and how many up
float steps_face();                   // where one looks who stands there with the station at his back
void build_domes(Solid& to);         // the great one, the small ones, and the clock tower
void build_long_front(Solid& to, const Land& land);  // along Flinders Street, and the walls to the railway
void build_sheds(Solid& to, const Land& land);       // the concourse, its roof along Swanston Street, and the roofs over the platforms

}  // namespace street
