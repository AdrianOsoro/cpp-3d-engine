// Which files the viewer knows, by how their names end.
#pragma once

#include <cstdint>
#include <filesystem>

namespace viewer {

enum class FileKind : std::uint8_t { unknown, gltf, shape, scene };
FileKind kind_of(const std::filesystem::path& file);  // large letters count as small ones

}  // namespace viewer
