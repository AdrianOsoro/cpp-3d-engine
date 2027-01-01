// Whoever turns snapshots into pictures. It keeps what is large and seldom changes, meshes, materials and textures, and gives a number for each.
#pragma once

#include <span>

#include "engine/render/ids.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/render/surface_material.hpp"
#include "engine/render/view.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/texture.hpp"

namespace engine {

// keep() and change() copy what they are given. They throw std::invalid_argument if it does not fit (must_fit() of each says when), and keep() throws
// NoRoom (platform/painter.hpp) if there is no memory left for it; then all that was kept before is still good. To change or forget what is not there, or no longer, is a mistake
// that the log tells, and nothing happens. What is forgotten may still be in a snapshot: then a mesh is not drawn, a material is plain and white, and a
// material without its texture is plain.
class Renderer {
public:
    virtual ~Renderer() = default;

    virtual MeshId keep(const Shape& mesh) = 0;
    // Its corners lie elsewhere from the next picture on, as those of a flag in the wind: as many as before, and the same triangles.
    virtual void change(MeshId mesh, std::span<const ShapeCorner> corners) = 0;
    virtual void forget(MeshId mesh) = 0;

    virtual MaterialId keep(const SurfaceMaterial& material) = 0;
    virtual void change(MaterialId material, const SurfaceMaterial& to) = 0;  // all that is made of it, from the next picture on
    virtual void forget(MaterialId material) = 0;

    virtual TextureId keep(const Image& colours) = 0;
    virtual TextureId keep(const Relief& relief) = 0;
    virtual void change(TextureId texture, const Image& to) = 0;  // of any size, but colours stay colours and a relief a relief
    virtual void change(TextureId texture, const Relief& to) = 0;
    virtual void forget(TextureId texture) = 0;

    // One picture for each view, all of the same moment. Each ViewId may be there once; a view that cannot be drawn (can_draw()) is left out, and the log
    // tells. The snapshot is the caller's again as soon as this returns.
    virtual void draw(const Snapshot& snapshot, std::span<const View> views) = 0;
    // Gives back what the pictures of this view have left behind. If it is drawn again, it begins anew.
    virtual void forget_view(ViewId view) = 0;
};

}  // namespace engine
