#pragma once
// Only in the build for others (preset "package"), where it stands in for PROJECT_DIR: the folder the program lies in, wherever
// that was unpacked and wherever it is started from.
#include <filesystem>

namespace engine::package {

inline std::filesystem::path program_folder() { return std::filesystem::read_symlink("/proc/self/exe").parent_path(); }

}  // namespace engine::package
