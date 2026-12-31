// A tree in autumn, grown by rules: a trunk that parts again and again, and twigs with leaves cut out of a picture. Each seed is another tree.
#pragma once

#include <cstdint>

#include "engine/view/coverings.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/texture.hpp"

namespace lab {

struct AutumnTree {
    engine::Shape wood, leaves;  // it stands on the ground at the middle, 7 to 9 metres high
    engine::Shape wood_afar, leaves_afar;  // the same tree with a fifth of the triangles, for afar and for its shadow
};
AutumnTree grow_tree(std::uint32_t seed);

// What the leaves wear: twigs in three of its quarters, four single leaves in the last. The fourth number says where there is a leaf.
engine::Image make_leaves();
engine::Covering make_bark();  // with ridges along the trunk; `down` in the picture is along it
// Leaves that lie about: `many` of them between those corners, a little above the ground.
engine::Shape scatter_leaves(engine::Vec3 low, engine::Vec3 high, int many, std::uint32_t seed);

}  // namespace lab
