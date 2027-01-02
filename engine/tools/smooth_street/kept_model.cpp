#include "engine/tools/smooth_street/kept_model.hpp"

#include <algorithm>

namespace street {

namespace {

engine::TextureId one_of(const std::vector<engine::TextureId>& all, std::uint32_t number) { return number < all.size() ? all[number] : engine::TextureId{}; }

engine::PictureUse<engine::TextureId> with(const engine::PictureUse<engine::ShapePicture>& from, const std::vector<engine::TextureId>& all) {
    return {.picture = one_of(all, from.picture.number), .set = from.set, .moved = from.moved, .across = from.across, .down = from.down};
}

}  // namespace

KeptModel::KeptModel(engine::Renderer& renderer, const engine::ShapeModel& from) : renderer_(renderer) {
    for (const engine::Image& image : from.pictures) {
        pictures_.push_back(renderer.keep(image));
    }
    for (const engine::NumberImage& image : from.numbers) {
        numbers_.push_back(renderer.keep(image));
    }
    for (const engine::Relief& relief : from.reliefs) {
        reliefs_.push_back(renderer.keep(relief));
    }
    for (const engine::ShapePart& part : from.parts) {
        const engine::ShapeMaterial& one = from.materials.at(part.material);
        engine::SurfaceMaterial look{.surface = one.maps ? surface_beside_maps(one) : surface_of(one), .colour = one_of(pictures_, one.picture), .relief = one.maps ? engine::TextureId{} : one_of(reliefs_, one.relief)};
        if (one.maps) {
            const engine::SurfaceMaps<engine::ShapePicture>& m = *one.maps;
            look.maps = engine::SurfaceMaps<engine::TextureId>{.colour = with(m.colour, pictures_), .normals = with(m.normals, numbers_), .rough_metal = with(m.rough_metal, numbers_), .shade = with(m.shade, numbers_), .glow = with(m.glow, pictures_),
                                                               .rough = m.rough, .metal = m.metal, .glows = m.glows, .normal_scale = m.normal_scale, .shade_strength = m.shade_strength, .alpha = m.alpha, .opacity = m.opacity,
                                                               .cut_at = m.cut_at, .both_sides = m.both_sides, .ior = m.ior, .specular = m.specular, .specular_colour = m.specular_colour};
        }
        parts_.push_back({.mesh = renderer.keep(part.shape), .stuff = one.name, .look = look});
    }
}
KeptModel::~KeptModel() {
    std::ranges::for_each(parts_, [&](const Part& part) { renderer_.forget(part.mesh); });
    for (const auto* const all : {&pictures_, &numbers_, &reliefs_}) {
        std::ranges::for_each(*all, [&](engine::TextureId id) { renderer_.forget(id); });
    }
}

}  // namespace street
