// Tells why a frame was slow.
#pragma once

#include <filesystem>

#include "engine/base/errands.hpp"

namespace tools {

// Says what took so long in the frame before this one, and lets an errand write what all threads did.
void explain(double frame, const std::filesystem::path& folder, engine::Errands& errands);

}  // namespace tools
