// What a glTF material says point by point, as SurfaceMaps and ShapeOriginal have it, and where its pictures lie. Used by gltf_materials.cpp and gltf.cpp alone.
#pragma once

#include <cgltf.h>

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/tools/convert/gltf.hpp"
#include "engine/tools/convert/gltf_pictures.hpp"

namespace convert {

// A mesh may have many sets of places on pictures, and we have two: ShapeCorner has glTF's first, and ShapeExtra one other. Programs that write glTF like to give each
// picture of a material a set of its own with the same numbers in all of them, so those count as one.
class PlaceSets {
public:
    explicit PlaceSets(const cgltf_data& data);
    int of(const cgltf_material& material, int set) const;  // the first that says the same wherever this material is
    int second(const cgltf_material* material) const;       // the one that ShapeExtra has
    bool needs_second(const cgltf_material* material) const;  // whether a picture lies on it
private:
    struct Sets {
        std::vector<std::pair<int, int>> same;  // a set, and the first that says the same
        int second = 0;                         // 0: none
    };
    std::unordered_map<const cgltf_material*, Sets> sets_;  // of those that use more than the first
};

// The picture that says how the one picture of a whole surface lies, for whoever draws only that: ShapeCorner::texture is moved, turned and scaled as this one is.
const cgltf_texture_view* leading(const cgltf_material& from);
using HowMoved = std::array<float, 6>;  // as PictureUse::moved
std::array<float, 2> moved(const HowMoved& how, const std::array<float, 2>& at);

// Fills `maps` and `original` of `to`, whose numbers for all of the surface are there already.
void add_maps(const cgltf_material& from, engine::ShapeMaterial& to, Pictures& pictures, const PlaceSets& sets, std::vector<std::string>& left_out);

}  // namespace convert
