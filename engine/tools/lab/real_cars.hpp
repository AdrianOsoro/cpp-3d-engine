// Models of cars from a folder, which scripts/prepare-cars.sh has made ready: they stand in the lab as a scene, but only when someone asks for them.
#pragma once

#include <filesystem>
#include <vector>

namespace lab {

inline constexpr const char* kRealCars = "Real cars";  // the scene's name

// From now on scenes() has it. Call it once, before the lab begins. The files are read when the scene is opened.
void offer_cars(const std::filesystem::path& folder);
const std::filesystem::path& offered_cars();  // empty if there are none
// Those that are ready in it, in order of their names. Throws std::runtime_error if there is none.
std::vector<std::filesystem::path> cars_in(const std::filesystem::path& folder);

}  // namespace lab
