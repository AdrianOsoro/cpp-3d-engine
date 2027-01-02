// The materials of a glTF model with their pictures, and what both halves of its reader need. Used by gltf.cpp alone.
#pragma once

#include <cgltf.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "engine/tools/convert/gltf.hpp"
#include "engine/tools/convert/gltf_maps.hpp"

namespace convert {

inline constexpr std::uint64_t kLargestFile = std::uint64_t{1} << 30;

[[noreturn]] void refuse(const std::string& why);
void tell(std::vector<std::string>& left_out, bool there, std::string what);  // each only once

// Other files that the model names must lie beside it or below: a model from a stranger must not make us read anything else. Returns the
// name in plain letters; data that stands in the text itself has none.
std::string must_be_near(const char* uri);

// Adds them all to `out`, in their order, with the pictures and reliefs that they wear. `folder`: where the model lies.
void add_materials(Read& out, std::span<const cgltf_material> materials, const std::filesystem::path& folder, const PlaceSets& sets);

// Whether its alpha mode MASK leaves nothing of it, whatever its picture says: no picture makes a colour's alpha larger.
bool is_nothing(const cgltf_material& material);

// Moves, turns and scales places on a picture as the material says. True if it did: then where the picture's right is has to be worked out anew.
bool lay_as_told(const cgltf_material* material, std::vector<std::array<float, 2>>& textures);

}  // namespace convert
