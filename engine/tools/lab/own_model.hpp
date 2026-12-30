// A model from a file, which engine_convert has made: it stands in the lab among the scenes, but only when someone asks for one.
#pragma once

#include <filesystem>

namespace lab {

inline constexpr const char* kOwnModel = "Your model";  // the scene's name

// From now on scenes() has it. Call it once, before the lab begins. The file is read when the scene is opened.
void offer_model(const std::filesystem::path& file);

}  // namespace lab
