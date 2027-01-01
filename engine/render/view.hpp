// One look at a Snapshot: the picture on the screen, a mirror in a car, a map in the corner.
#pragma once

#include <optional>

#include "engine/render/ids.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/eye.hpp"

namespace engine {

struct View {
    ViewId id{};  // the same for as long as it is the same look: what the pictures before have left behind goes by this
    Camera camera{};
    int width = 0, height = 0;         // in pixels
    std::optional<EyeRules> exposure{}; // none: as the day says
};
// Whether a picture can be made of it: it has a size that every card takes, and its camera stands somewhere and looks somewhere.
bool can_draw(const View& view);

}  // namespace engine
