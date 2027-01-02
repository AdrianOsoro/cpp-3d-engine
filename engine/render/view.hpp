// One look at a Snapshot: the picture on the screen, a mirror in a car, a map in the corner.
#pragma once

#include <optional>
#include <span>

#include "engine/render/ids.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/eye.hpp"

namespace engine {

struct View {
    ViewId id{};  // the same for as long as it is the same look: what the pictures before have left behind goes by this
    Camera camera{};
    int width = 0, height = 0;         // in pixels
    std::optional<EyeRules> exposure{}; // none: as the day says
    ViewMask sees = kEveryView;         // of things that are not for all, see Instance::shown_to. The first player of two sees 1, say, and the second 2

    // The card does nothing with these two yet, and the log tells whoever asks it for them: see tell_unmet().
    bool cut = false;  // nothing goes on from the last picture of this view, as in a film: another place, another level. What it has on the card stays, unlike with Renderer::forget_view()
    // Seconds that went by for whoever looks on, since the last picture of this view; also while the game rests, so that an eye goes on getting used to the
    // light. None: as many as Snapshot::seconds has grown.
    std::optional<double> passed{};
};

// Whether a picture can be made of it: it has a size that every card takes, its camera stands somewhere and looks somewhere, and no time went backwards.
// Every renderer asks this of each view before it draws it.
bool can_draw(const View& view);

// What of a View a renderer can do besides.
struct ViewSkills {
    bool cut = false, passed = false;
};
// For every renderer, once for each draw(): what these views want and it cannot do does not stop the picture, but the log tells.
void tell_unmet(std::span<const View> views, ViewSkills skills);

}  // namespace engine
