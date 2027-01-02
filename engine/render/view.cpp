#include "engine/render/view.hpp"

#include <cmath>

#include "engine/base/must.hpp"
#include "engine/render/from_eye.hpp"
#include "engine/view/texture.hpp"

namespace engine {

bool can_draw(const View& view) {
    const Camera& c = view.camera;
    const auto looks = [](Vec3 way) { return std::isfinite(dot(way, way)) && dot(way, way) > 0; };
    const auto above_0 = [](float number) { return number > 0 && std::isfinite(number); };
    return view.width > 0 && view.height > 0 && view.width <= kMostTextureEdge && view.height <= kMostTextureEdge && is_in_reach(c.eye) && looks(c.forward) && looks(c.right) &&
           looks(c.up) && above_0(c.half_width) && above_0(c.half_height) && above_0(c.nearest) && (!view.passed || (*view.passed >= 0 && std::isfinite(*view.passed)));
}

void tell_unmet(std::span<const View> views, ViewSkills skills) {
    for (const View& view : views) {
        static_cast<void>(ENGINE_SHOULD(!view.cut || skills.cut));
        static_cast<void>(ENGINE_SHOULD(!view.passed || skills.passed));
    }
}

}  // namespace engine
