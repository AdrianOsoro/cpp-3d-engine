// Reads a picture for a surface, PNG or JPEG.
#pragma once

#include "engine/base/bytes.hpp"
#include "engine/view/texture.hpp"

namespace convert {

struct Size {
    int width = 0, height = 0;
};
Size size_of_picture(engine::ByteView file);  // looks only at its beginning
// The file may come from a stranger. Both throw std::runtime_error, saying why, if it is wrong, larger than kMostTextureEdge, or of another kind.
engine::Image read_picture(engine::ByteView file);

}  // namespace convert
