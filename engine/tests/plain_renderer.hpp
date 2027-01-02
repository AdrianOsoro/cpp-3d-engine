// A Renderer for tests that need one and no picture.
#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/base/no_room.hpp"
#include "engine/render/renderer.hpp"
#include "engine/view/packed_texture.hpp"

namespace engine {

// Draws nothing, and counts. It has only what a Renderer must have, and keep() and change() are told apart by what they get.
class PlainRenderer final : public Renderer {
public:
    MeshId keep(const Shape& mesh) override { must_fit(mesh); return meshes_.add(mesh.corners.size()); }
    MeshId keep(const Shape& mesh, const ShapeLevels& levels) override { must_fit(levels, mesh.corners.size()); return keep(mesh); }
    void change(MeshId, std::span<const ShapeCorner>) override {}
    void forget(MeshId mesh) override { meshes_.remove(mesh); }
    MaterialId keep(const SurfaceMaterial& material) override { 
        must_fit(material);
        if (kept_materials == room_for_materials) {
            throw NoRoom("no room for a material");
        }
        const MaterialId id = materials_.add(material);
        ++kept_materials;
        return id;
    }
    void change(MaterialId material, const SurfaceMaterial& to) override { *materials_.find(material) = to; }
    void forget(MaterialId material) override { kept_materials -= materials_.remove(material) ? 1 : 0; }
    TextureId keep(const Image& colours) override { must_fit(colours); return textures_.add(1); }
    TextureId keep(const Relief& relief) override { must_fit(relief); return textures_.add(2); }
    TextureId keep(const NumberImage& numbers) override { must_fit(numbers); return textures_.add(3); }
    TextureId keep(const PackedTexture& packed) override { must_fit(packed); return textures_.add(4); }
    void change(TextureId, const Image&) override {}
    void change(TextureId, const Relief&) override {}
    void change(TextureId, const NumberImage&) override {}
    void change(TextureId, const PackedTexture&) override {}
    void forget(TextureId texture) override { textures_.remove(texture); }
    void use_waters(std::span<const Water> waters) override { sorts = waters.size(); }
    void use_patterns(const Patterns& patterns) override { sorts += patterns.images.size(); }
    void draw(const Snapshot& snapshot, std::span<const View> views) override {
        snapshot.must_take(takes);
        tell_unmet(views, {});
        seconds = snapshot.seconds;
        for (const MeshId mesh : snapshot.meshes()) {
            drawn += meshes_.find(mesh) == nullptr ? 0 : views.size();
        }
    }
    void forget_view(ViewId) override {}
    const SurfaceMaterial* find(MaterialId material) const { return materials_.find(material); }

    std::vector<PartKind> takes;  // the parts of a snapshot that it pretends to draw
    std::size_t kept_materials = 0, room_for_materials = 1000;
    std::size_t drawn = 0, sorts = 0;
    double seconds = 0;

private:
    Handles<MeshId, std::size_t> meshes_;
    SurfaceMaterials materials_;
    Handles<TextureId, int> textures_;
};

}  // namespace engine
