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

    // The card does nothing with these two yet, and the log tells whoever asks it for them: see ViewSkills.
    bool cut = false;  // nothing goes on from the last picture of this view, as in a film: another place, another level. What it has on the card stays, unlike with Renderer::forget_view()
    // Seconds that went by for whoever looks on, since the last picture of this view; also while the game rests, so that an eye goes on getting used to the
    // light. None: as many as Snapshot::seconds has grown.
    std::optional<double> passed{};
};

// What of a View a renderer can do besides. Each says so for itself when it asks can_draw(); one that says nothing can do none of it.
struct ViewSkills {
    bool cut = false, passed = false;
};
// Whether a picture can be made of it: it has a size that every card takes, its camera stands somewhere and looks somewhere, and no time went backwards.
// Every renderer asks this of each view before it draws it. What the view wants and the renderer cannot do does not stop the picture, but the log tells.
bool can_draw(const View& view, ViewSkills skills = {});

}  // namespace engine
