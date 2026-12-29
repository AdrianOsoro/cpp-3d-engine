// Shows how the land is cut up and what of it is still to come, as lines in the picture: regions in blue with their numbers,
// the sections of single metres near the eye in green, and whatever is still loading in orange.
#pragma once

#include <vector>

#include "engine/draw/debug_lines.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/world_loader.hpp"

namespace engine {

class LandBorders {
public:
    static constexpr Colour kRegion{70, 130, 255}, kSection{60, 220, 90}, kComing{255, 150, 30};
    static constexpr double kNear = 48;      // metres: sections up to here, or the picture would be full of them
    static constexpr double kNumbers = 700;  // and the numbers of regions

    void draw(const WorldLoader& loader, const Camera& camera, DebugLines& lines);

private:
    std::vector<WorldLoader::LandPart> regions_, columns_;  // kept, so that no picture asks for memory
};

}  // namespace engine
