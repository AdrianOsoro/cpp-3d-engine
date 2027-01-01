#include "engine/tools/view_model/kinds.hpp"

#include <algorithm>
#include <string>

namespace viewer {

FileKind kind_of(const std::filesystem::path& file) {
    std::string ending = file.extension().string();
    std::ranges::transform(ending, ending.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return ending == ".glb" || ending == ".gltf" ? FileKind::gltf : ending == ".shape" ? FileKind::shape : ending == ".scene" ? FileKind::scene : FileKind::unknown;
}

}  // namespace viewer
