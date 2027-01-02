// From the light of a slow picture to one that a screen or a file can have.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "engine/still/trace.hpp"
#include "engine/view/eye.hpp"

namespace engine::still {

struct Still {
    Light light;
    float exposure = 1;              // that it is shown with
    std::set<std::string> left_out;  // what is in the scene and not in the picture, or is there otherwise than in nature, in words for the user
    std::size_t triangles = 0, lamps = 0;  // met, and asked: of all that shines but sun and sky
    double seconds = 0;              // that it took
};

// What an eye that has had time to get used to this picture multiplies the day's exposure by. As on the card, see shaders/eye.frag.
float eye_used_to(const Light& light, float exposure, const EyeRules& rules);
// Three bytes a pixel from the upper left, by the same curve as on the card. Without the glow round bright things, which is the eye's and not the light's.
std::vector<std::uint8_t> shown(const Light& light, float exposure);
// The light itself, in floats, as a file PFM: for comparing. Throws std::runtime_error if it cannot be written.
void write_light(const std::filesystem::path& path, const Light& light);

}  // namespace engine::still
