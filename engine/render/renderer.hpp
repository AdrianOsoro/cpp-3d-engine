// Whoever turns snapshots into pictures. It keeps what is large and seldom changes, meshes, materials and textures, and gives a number for each.
#pragma once

#include <span>
#include <variant>

#include "engine/render/ids.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/render/surface_material.hpp"
#include "engine/render/view.hpp"
#include "engine/view/number_image.hpp"
#include "engine/view/packed_texture.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/shape_levels.hpp"
#include "engine/view/texture.hpp"
#include "engine/view/water.hpp"

namespace engine {

// keep() and change() copy what they are given. They throw std::invalid_argument if it does not fit (must_fit() of each says when), and keep() throws
// NoRoom (base/no_room.hpp) if there is no memory left for it; then all that was kept before is still good. To change or forget what is not there, or no longer, is a mistake
// that the log tells, and nothing happens. What is forgotten may still be in a snapshot: then a mesh is not drawn, a material is plain and white, and a
// material without its texture is plain.
class Renderer {
public:
    virtual ~Renderer() = default;

    virtual MeshId keep(const Shape& mesh) = 0;
    virtual MeshId keep(const Shape& mesh, const ShapeLevels& /*simpler ones of it, for far away*/) { return keep(mesh); }
    // Its corners lie elsewhere from the next picture on, as those of a flag in the wind: as many as before, and the same triangles.
    virtual void change(MeshId mesh, std::span<const ShapeCorner> corners) = 0;
    virtual void forget(MeshId mesh) = 0;

    virtual MaterialId keep(const SurfaceMaterial& material) = 0;
    virtual void change(MaterialId material, const SurfaceMaterial& to) = 0;  // all that is made of it, from the next picture on
    virtual void forget(MaterialId material) = 0;

    virtual TextureId keep(const Image& colours) = 0;
    virtual TextureId keep(const Relief& relief) = 0;
    virtual TextureId keep(const NumberImage& numbers) = 0;
    // Any of the three as the converter has packed it: the same to look at, and a quarter of the memory where the card can read it. Who takes none that are packed gets it unpacked.
    virtual TextureId keep(const PackedTexture& packed) {
        return std::visit([this](const auto& picture) { return keep(picture); }, plain(packed));
    }
    virtual void change(TextureId texture, const Image& to) = 0;  // of any size, but what it is stays: colours, a relief, shares or normals. One image that is used as two of these is kept twice
    virtual void change(TextureId texture, const Relief& to) = 0;
    virtual void change(TextureId texture, const NumberImage& to) = 0;
    virtual void change(TextureId texture, const PackedTexture& to) {
        std::visit([&](const auto& picture) { change(texture, picture); }, plain(to));
    }
    virtual void forget(TextureId texture) = 0;

    // What WaterSurface::water means, from now on: 1 is the first of these, and there are at most kMostWaters, or it throws std::invalid_argument. Until it is
    // told, no water is drawn. Kept here and not in each snapshot, for a game has few and they seldom change.
    virtual void use_waters(std::span<const Water> waters) = 0;
    // The same for what Material::pattern means, see Painter::use_patterns(). Only materials of cells have such a number; those of a snapshot name their own
    // pictures, so without cells nothing wears them.
    virtual void use_patterns(const Patterns& patterns) = 0;

    // One picture for each view, all of the same moment. Each ViewId may be there once; a view that cannot be drawn (can_draw()) is left out, and the log
    // tells. The snapshot is the caller's again as soon as this returns. What it holds and this renderer cannot draw is never passed over in silence: a part
    // that it does not take (Snapshot::must_take()) is a std::invalid_argument, and of what a view asks for in vain the log tells (tell_unmet()).
    virtual void draw(const Snapshot& snapshot, std::span<const View> views) = 0;
    // Gives back what the pictures of this view have left behind. If it is drawn again, it begins anew.
    virtual void forget_view(ViewId view) = 0;
};

}  // namespace engine
