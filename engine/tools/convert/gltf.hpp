// Reads a model in glTF 2.0, as .gltf or .glb, the way Blender and others export it.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "engine/view/shape_file.hpp"

namespace convert {

struct Read {
    engine::ShapeModel model;           // one part for each material, all things of the scene put in their places
    std::vector<std::string> drawn_otherwise{};  // what is in the model, but does not look or work as the file says as long as it is drawn as it is today; in words, too
    std::vector<std::string> left_out;  // what the file has and we do not take, in words for the user; also every extension that we do not know
};
// The file may come from a stranger. Throws std::runtime_error, saying why, if it is wrong or needs an extension that we do not know.
Read read_gltf(const std::filesystem::path& path);

}  // namespace convert
