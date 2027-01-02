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
    // Only what is worn: a model may have pictures that nobody draws. Packed ones are the same to look at.
    const auto keep_all = [&](std::vector<engine::TextureId>& to, const auto& all, const std::vector<engine::PackedTexture>& packed, const auto& is_worn) {
        to.resize(all.size());
        for (std::uint32_t i = 0; i < all.size(); ++i) {
            if (std::ranges::any_of(from.materials, [&](const engine::ShapeMaterial& one) { return is_worn(one, i); })) {
                to[i] = i < packed.size() && !packed[i].empty() ? renderer.keep(packed[i]) : renderer.keep(all[i]);
            }
        }
    };
    keep_all(pictures_, from.pictures, from.packed_pictures, [](const engine::ShapeMaterial& one, std::uint32_t i) { return one.maps ? one.maps->colour.picture.number == i || one.maps->glow.picture.number == i : one.picture == i; });
    keep_all(numbers_, from.numbers, from.packed_numbers, [](const engine::ShapeMaterial& one, std::uint32_t i) { return one.maps && (one.maps->normals.picture.number == i || one.maps->rough_metal.picture.number == i || one.maps->shade.picture.number == i); });
    keep_all(reliefs_, from.reliefs, from.packed_reliefs, [](const engine::ShapeMaterial& one, std::uint32_t i) { return !one.maps && one.relief == i; });
    for (const engine::ShapePart& part : from.parts) {
        const engine::ShapeMaterial& one = from.materials.at(part.material);
        engine::SurfaceMaterial look{.surface = one.maps ? surface_beside_maps(one) : surface_of(one), .colour = one.maps ? engine::TextureId{} : one_of(pictures_, one.picture), .relief = one.maps ? engine::TextureId{} : one_of(reliefs_, one.relief)};
        if (one.maps) {
            const engine::SurfaceMaps<engine::ShapePicture>& m = *one.maps;
            look.maps = engine::SurfaceMaps<engine::TextureId>{.colour = with(m.colour, pictures_), .normals = with(m.normals, numbers_), .rough_metal = with(m.rough_metal, numbers_), .shade = with(m.shade, numbers_), .glow = with(m.glow, pictures_),
                                                               .rough = m.rough, .metal = m.metal, .glows = m.glows, .normal_scale = m.normal_scale, .shade_strength = m.shade_strength, .alpha = m.alpha, .opacity = m.opacity,
                                                               .cut_at = m.cut_at, .both_sides = m.both_sides, .ior = m.ior, .specular = m.specular, .specular_colour = m.specular_colour};
        }
        parts_.push_back({.mesh = renderer.keep(part.shape, part.levels), .stuff = one.name, .look = look});
    }
}
KeptModel::~KeptModel() {
    std::ranges::for_each(parts_, [&](const Part& part) { renderer_.forget(part.mesh); });
    for (const auto* const all : {&pictures_, &numbers_, &reliefs_}) {
        std::ranges::for_each(*all, [&](engine::TextureId id) {
            if (id != engine::TextureId{}) {
                renderer_.forget(id);
            }
        });
    }
}

}  // namespace street
