#include "engine/view/camera.hpp"

#include <cmath>
#include <numbers>

namespace engine {

Camera Camera::looking(Place from, Place to, float degrees, int width, int height) {
    Camera camera;
    camera.eye = from;
    camera.forward = unit(to - from);
    const bool straight = std::abs(camera.forward.y) > 0.999F;  // up or down, where "up" does not say which way to turn
    camera.right = unit(cross(camera.forward, straight ? Vec3{0, 0, -1} : Vec3{0, 1, 0}));
    camera.up = cross(camera.right, camera.forward);
    camera.half_width = std::tan(degrees * std::numbers::pi_v<float> / 360);
    camera.half_height = camera.half_width * static_cast<float>(height) / static_cast<float>(width);
    return camera;
}

bool Camera::sees(Vec3 low, Vec3 high) const {
    // The box is outside if even its corner furthest along a plane's direction lies behind that plane.
    const auto reaches = [&](Vec3 inward, float least) {
        const Vec3 corner{inward.x > 0 ? high.x : low.x, inward.y > 0 ? high.y : low.y, inward.z > 0 ? high.z : low.z};
        return dot(corner, inward) >= least;
    };
    return reaches(forward, nearest) && reaches(forward * half_width + right, 0) && reaches(forward * half_width - right, 0) &&
           reaches(forward * half_height + up, 0) && reaches(forward * half_height - up, 0);
}

}  // namespace engine
