// A model made of triangles, and its file: what engine_convert makes from glTF and a game loads.
//   "SHPE", u32 version, u64 checksum of the rest, then the rest: sections, each with four letters that say what it is, a u64 length and so many bytes. All numbers
//   are little-endian. shape_file.cpp lists the sections. What models get later becomes a section of its own, and no new version: a program that does not know it
//   skips it and says so.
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
// What the original says of a material besides SurfaceMaps: what `clear` in ShapeMaterial was worked out from, and the pictures that nobody draws yet. They are kept
// so that no model has to be converted again once somebody does.
struct ShapeOriginal {
    std::array<float, 3> colour{1, 1, 1};  // the one that is multiplied by the picture, before `clear` took its share of it
    float through = 0;                     // how much of the light that gets in passes through, whatever its colour: glTF's transmission
    PictureUse<ShapePicture> through_where{};  // kind shares: red
    PictureUse<ShapePicture> varnish{}, varnish_rough{}, varnish_normals{};  // shares: red; shares: green; normals
    float varnish_normal_scale = 1;
    PictureUse<ShapePicture> specular{}, specular_colour{};  // shares: the fourth number; of a screen
    friend bool operator==(const ShapeOriginal&, const ShapeOriginal&) = default;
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
    // What the original says, point by point. The numbers above are then what it comes to on average, for whoever wants one for all of it.
    std::optional<SurfaceMaps<ShapePicture>> maps{};
    std::optional<ShapeOriginal> original{};
    friend bool operator==(const ShapeMaterial&, const ShapeMaterial&) = default;
};
Surface surface_of(const ShapeMaterial& material);  // without its pictures
// The same for whoever draws its `maps` as well: it is as clear as light passes through it, and how much of it is there at all stands in the maps.
Surface surface_beside_maps(const ShapeMaterial& material);
// So much of the light that gets in passes through, 0 to 1, which takes away as much as its colour says. What is left of the colour is then that of what comes back.
void let_through(Surface& surface, float through);
struct ShapePart {
    Shape shape;
    std::uint32_t material = 0;
    // Whoever draws without `maps` has the corners look as they did before these were there: here other numbers stand in ShapeCorner::along. In the order of the corners, and
    // few or none. It goes when nobody draws that way any more.
    struct Before {
        std::uint32_t corner = 0;
        std::array<float, 4> along{};
        friend bool operator==(const Before&, const Before&) = default;
    };
    std::vector<Before> before{};
};
Shape without_maps(const ShapePart& part);  // its shape with `before` put in
// A lamp of the original, in the units of glTF. Nobody lights it yet.
struct ShapeLamp {
    std::string name;
    enum class Kind : std::uint8_t { sun, point, spot } kind = Kind::point;
    std::array<float, 3> colour{1, 1, 1};  // linear
    float strength = 1;                    // candela, and of a sun lux
    float range = 0;                       // metres; 0: as far as light goes
    float inner = 0, outer = 0.7853982F;   // of a spot, from its middle line: up to where it is full, and where it ends. Radians
    Vec3 at{}, way{0, 0, -1};               // where it stands and looks while nothing moves
};
struct ShapeModel {  // in metres, +y up, its front looks to -z
    std::vector<Image> pictures;
    std::vector<Relief> reliefs;
    std::vector<ShapeMaterial> materials;
    std::vector<ShapePart> parts;
    Skeleton skeleton{};         // without bones: it is stiff. Otherwise every part has a skin
    std::vector<Clip> clips{};   // what it can do
    std::vector<NumberImage> numbers{};  // for SurfaceMaps
    std::vector<ShapeLamp> lamps{};
};
// Throws std::invalid_argument if a part has no material, a material wants a picture or a relief that is not there or is of another kind, a skin a bone, or a
// number is not finite or out of its bounds.
void must_fit(const ShapeModel& model);

Bytes packed(const ShapeModel& model);
// `unknown` gets one line for each section that this program does not know, in words for the user. Without it the log tells.
ShapeModel unpacked(ByteView bytes, std::vector<std::string>* unknown = nullptr);
void save_shape_model(const std::filesystem::path& path, const ShapeModel& model);
ShapeModel load_shape_model(const std::filesystem::path& path, std::vector<std::string>* unknown = nullptr);  // the errors name the file

}  // namespace engine
