// The Renderer (render/renderer.hpp) that takes its time: it gets the same snapshots as the card's and gives the true picture of them, by following light. Seconds or
// minutes for each, on the processor alone. For stills as in a film, and as the measure of what the card draws in a few milliseconds.
//
//   Jobs jobs;
//   still::StillRenderer renderer(jobs, {.paths = 256});
//   ... keep meshes and materials, fill a snapshot, as for any Renderer ...
//   renderer.draw(snapshot, std::array{view});
//   const still::Still& picture = renderer.picture(view.id);
//   write_png(path, picture.light.width, picture.light.height, still::shown(picture.light, picture.exposure));
//
// It names what it leaves out, in Still::left_out.
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <span>

#include "engine/base/handles.hpp"
#include "engine/base/jobs.hpp"
#include "engine/render/renderer.hpp"
#include "engine/still/film.hpp"

namespace engine::still {

class StillRenderer final : public Renderer {
public:
    explicit StillRenderer(Jobs& jobs, const Rules& rules = {});

    MeshId keep(const Shape& mesh) override;
    MeshId keep(const Shape& mesh, const ShapeLevels& levels) override;  // the levels are left out: a true picture shows everything whole
    void change(MeshId mesh, std::span<const ShapeCorner> corners) override;
    void forget(MeshId mesh) override;
    MaterialId keep(const SurfaceMaterial& material) override;
    void change(MaterialId material, const SurfaceMaterial& to) override;
    void forget(MaterialId material) override;
    TextureId keep(const Image& colours) override;
    TextureId keep(const Relief& relief) override;
    TextureId keep(const NumberImage& numbers) override;  // for SurfaceMaps: its directions, roughness and the like
    TextureId keep(const PackedTexture& packed) override;  // unpacked
    void change(TextureId texture, const Image& to) override;
    void change(TextureId texture, const Relief& to) override;
    void change(TextureId texture, const NumberImage& to) override;
    void change(TextureId texture, const PackedTexture& to) override;
    void forget(TextureId texture) override;
    void use_waters(std::span<const Water>) override {}  // no water is drawn yet, and a picture with some says so
    void use_patterns(const Patterns&) override {}       // nothing here wears them, see Renderer

    void use(const Rules& rules) { rules_ = rules; }  // from the next picture on
    void draw(const Snapshot& snapshot, std::span<const View> views) override;
    void forget_view(ViewId view) override { pictures_.erase(view); }

    const Still& picture(ViewId view) const;  // the last of this view. std::out_of_range if there is none

private:
    void change_picture(TextureId texture, PictureOf to);
    Made made_of(const SurfaceMaterial& material) const;
    void fill(World& world, const Snapshot& snapshot, const View& view, std::vector<Made>& made) const;

    Jobs& jobs_;
    Rules rules_;
    Handles<MeshId, KeptMesh> meshes_;
    SurfaceMaterials materials_;
    Handles<TextureId, PictureOf> pictures_kept_;
    std::map<ViewId, Still> pictures_;
};

// The same for whoever draws: what was left out of any picture, then the picture itself.
Still finished(const World& world, const Daylight& day, const std::optional<EyeRules>& eye, const Camera& camera, int width, int height, const Rules& rules, Jobs& jobs);

}  // namespace engine::still
