// A model made of triangles, and its file: what engine_convert makes from glTF and a game loads.
//   "SHPE", u32 version, u64 checksum of the rest, then the rest: pictures, reliefs, materials, parts, bones and movements, all numbers little-endian.
// A file may come from anywhere, so reading it checks everything, and a wrong one is a std::runtime_error.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"
#include "engine/base/bytes.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/surface_maps.hpp"
#include "engine/view/texture.hpp"

namespace engine {

inline constexpr std::uint32_t kNoPicture = 0xffffffff;

// One of ShapeModel's pictures, by its place in the list: of `pictures` for colour and glow, of `numbers` for the others.
struct ShapePicture {
    std::uint32_t number = kNoPicture;
    friend bool operator==(const ShapePicture&, const ShapePicture&) = default;
};
struct ShapeMaterial {
    std::string name;
    std::array<float, 3> colour{1, 1, 1};  // of linear light
    float metal = 0;                       // 1: metal, 0: anything else
    float rough = 1;                       // 0: a mirror
    std::array<float, 3> glows{};          // light of its own, linear; may be above 1
    float clear = 0, varnish = 0, varnish_rough = 0.05F, holes = 0;  // as in Surface
    std::uint32_t picture = kNoPicture;    // which of the model's: the colour is multiplied by it
    std::uint32_t relief = kNoPicture;     // which of its reliefs
    // What the original says, point by point. The numbers above are then what it comes to on average, for whoever wants one for all of it. Not in files yet.
    std::optional<SurfaceMaps<ShapePicture>> maps{};
    friend bool operator==(const ShapeMaterial&, const ShapeMaterial&) = default;
};
Surface surface_of(const ShapeMaterial& material);  // without its pictures
struct ShapePart {
    Shape shape;
    std::uint32_t material = 0;
};
struct ShapeModel {  // in metres, +y up, its front looks to -z
    std::vector<Image> pictures;
    std::vector<Relief> reliefs;
    std::vector<ShapeMaterial> materials;
    std::vector<ShapePart> parts;
    Skeleton skeleton{};         // without bones: it is stiff. Otherwise every part has a skin
    std::vector<Clip> clips{};   // what it can do
    std::vector<NumberImage> numbers{};  // for SurfaceMaps
};
// Throws std::invalid_argument if a part has no material, a material wants a picture or a relief that is not there, a skin a bone, or a
// number is not finite or out of its bounds.
void must_fit(const ShapeModel& model);

Bytes packed(const ShapeModel& model);
ShapeModel unpacked(ByteView bytes);
void save_shape_model(const std::filesystem::path& path, const ShapeModel& model);
ShapeModel load_shape_model(const std::filesystem::path& path);  // the errors name the file

}  // namespace engine
