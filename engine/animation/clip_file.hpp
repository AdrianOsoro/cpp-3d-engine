// Skeletons and clips as bytes, for the files of models. Whatever comes from a file is checked, and a wrong one is a std::runtime_error.
#pragma once

#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"
#include "engine/base/bytes.hpp"

namespace engine {

void put(ByteWriter& to, const Skeleton& skeleton);
Skeleton take_skeleton(ByteReader& from);

class ClipFile {  // a class only because it looks inside a Clip
public:
    static void put(ByteWriter& to, const Clip& clip);
    static Clip take(ByteReader& from);
};

}  // namespace engine
