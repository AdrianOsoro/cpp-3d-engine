// The slow picture: for each pixel many paths from the eye into the scene, each going from surface to surface as light does, until it ends. Their mean is the light
// that comes to the eye, and nothing in it is guessed: the more paths, the less grain, half of it with four times as many.
//
// At each surface a path also asks the sun and one of the lamps what they send there, and where both ways find the same light, each counts by how likely it was to
// find it (E. Veach, "Robust Monte Carlo Methods for Light Transport Simulation", 1997).
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/still/beyond.hpp"
#include "engine/still/world.hpp"
#include "engine/view/camera.hpp"

namespace engine::still {

struct Rules {
    int paths = 64;          // for each pixel. Best 2, 4, 8, 16 ... many
    std::uint32_t seed = 1;  // another one gives other grain
    int longest = 100;       // surfaces on one path. Most end long before, by chance and with the right weight
    // After a dull surface, others count as at least so rough: then the spot of sun that a mirror or a puddle throws on a wall is soft instead of single bright points.
    // As much light as before, a little wider. 0: as it is.
    float soft_spots = 0.25F;
    std::optional<Vec3> even_light{};  // instead of the day, its sky, sun and air: the same light from all sides
    bool lamps_end = false;  // true: at their reach, as on the card. Light in nature does not
};

struct Light {  // a picture before anybody chose how bright it is shown
    int width = 0, height = 0;
    std::vector<Vec3> pixels;  // from the upper left, row by row, in the measure of Daylight
};

// What no slow picture shows or has otherwise than nature, whatever is in it, in words for the user.
std::vector<std::string_view> always_left_out();

// Throws std::invalid_argument if there is no path, or no pixel.
Light trace(const World& world, const Beyond& beyond, const Camera& camera, int width, int height, const Rules& rules, Jobs& jobs);

}  // namespace engine::still
