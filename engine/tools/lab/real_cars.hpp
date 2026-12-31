// Models of cars from a folder, which scripts/prepare-cars.sh has made ready: they stand in the lab as a scene, but only when someone asks for them.
#pragma once

#include <filesystem>

namespace lab {

inline constexpr const char* kRealCars = "Real cars";  // the scene's name

// From now on scenes() has it. Call it once, before the lab begins. The files are read when the scene is opened.
void offer_cars(const std::filesystem::path& folder);

}  // namespace lab
