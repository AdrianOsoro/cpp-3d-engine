#include "engine/view/flight.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine {

namespace {

constexpr double kSteepest = 89.5 * std::numbers::pi / 180;
constexpr double kSprint = 5;
constexpr double kFollow = 10;  // each second the velocity comes e^10 times closer to the wish

}  // namespace

Gaze Gaze::towards(Place from, Place to) {
    const double x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    return {std::atan2(x, -z), std::clamp(std::atan2(y, std::hypot(x, z)), -kSteepest, kSteepest)};
}

void Gaze::turn(const Actions& actions) {
    yaw = std::remainder(yaw + static_cast<double>(actions.turn_right), 2 * std::numbers::pi);
    pitch = std::clamp(pitch + static_cast<double>(actions.turn_up), -kSteepest, kSteepest);
}

Camera Gaze::camera(Place eye, float degrees, int width, int height) const {
    Camera camera;
    camera.eye = eye;
    const auto sin_yaw = static_cast<float>(std::sin(yaw)), cos_yaw = static_cast<float>(std::cos(yaw));
    const auto sin_pitch = static_cast<float>(std::sin(pitch)), cos_pitch = static_cast<float>(std::cos(pitch));
    camera.forward = {sin_yaw * cos_pitch, sin_pitch, -cos_yaw * cos_pitch};
    camera.right = {cos_yaw, 0, sin_yaw};
    camera.up = cross(camera.right, camera.forward);
    camera.half_width = std::tan(degrees * std::numbers::pi_v<float> / 360);
    camera.half_height = camera.half_width * static_cast<float>(height) / static_cast<float>(width);
    return camera;
}

void Flight::step(const Actions& actions, double seconds) {
    gaze.turn(actions);
    const Camera look = gaze.camera(eye, 90, 1, 1);
    const float rise = (actions.is_held(Action::jump) ? 1.0F : 0.0F) - (actions.is_held(Action::crouch) ? 1.0F : 0.0F);
    const auto fast = static_cast<float>(speed * (actions.is_held(Action::sprint) ? kSprint : 1));
    const Vec3 wish = (look.forward * actions.forward + look.right * actions.right + Vec3{0, rise, 0}) * fast;
    // The exact way of a velocity that nears the wish by the same share in equal times: its sum over the frame, not just its
    // value at the end, or a slow computer would fly further.
    const double left = std::exp(-kFollow * seconds);
    const Vec3 gap = velocity - wish;
    const auto way = [&](float to, float from) { return static_cast<double>(to) * seconds + static_cast<double>(from) * (1 - left) / kFollow; };
    eye = {eye.x + way(wish.x, gap.x), eye.y + way(wish.y, gap.y), eye.z + way(wish.z, gap.z)};
    velocity = wish + gap * static_cast<float>(left);
}

}  // namespace engine
