// A picture as a PNG file that every program opens, but not packed: three bytes a pixel and a little more. To pack it needs zlib, which the engine does without.
#pragma once

#include <cstdint>
#include <span>

#include "engine/base/bytes.hpp"

namespace viewer {

// `rgb`: three bytes a pixel, row by row from the top.
engine::Bytes png_of(int width, int height, std::span<const std::uint8_t> rgb);

}  // namespace viewer
