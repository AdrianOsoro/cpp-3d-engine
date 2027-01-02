#include "engine/view/shown_model.hpp"

#include <algorithm>

namespace engine {

ShownModel::ShownModel(Painter& painter, const ShapeModel& model) : painter_(painter) {
    must_fit(model);
    pictures_.reserve(model.pictures.size());
    reliefs_.reserve(model.reliefs.size());
    parts_.reserve(model.parts.size());  // so that nothing can fail between keeping a thing and writing down that we did
    try {
        // Only those that are worn here: a painter knows no SurfaceMaps, and what is there for these alone would fill the card for nothing.
        const auto is_packed = [](const std::vector<PackedTexture>& packed, std::size_t i) { return i < packed.size() && !packed[i].empty(); };
        for (std::uint32_t i = 0; i < model.pictures.size(); ++i) {
            pictures_.push_back(!std::ranges::contains(model.materials, i, &ShapeMaterial::picture) ? TextureHandle{} : is_packed(model.packed_pictures, i) ? painter.keep_packed(model.packed_pictures[i]) : painter.keep_textures({&model.pictures[i], 1}));
        }
        for (std::size_t i = 0; i < model.reliefs.size(); ++i) {
            reliefs_.push_back(is_packed(model.packed_reliefs, i) ? painter.keep_packed(model.packed_reliefs[i]) : painter.keep_reliefs({&model.reliefs[i], 1}));
        }
        for (const ShapePart& part : model.parts) {
            const ShapeMaterial& m = model.materials[part.material];
            parts_.push_back({.material = m.name,
                              .shape = painter.keep_shape(part.before.empty() ? part.shape : without_maps(part)),
                              .picture = m.picture != kNoPicture ? pictures_[m.picture] : TextureHandle{},
                              .relief = m.relief != kNoPicture ? reliefs_[m.relief] : TextureHandle{},
                              .surface = surface_of(m),
                              .things = {}});
            for (const ShapeCorner& corner : part.shape.corners) {
                low_ = {std::min(low_.x, corner.at.x), std::min(low_.y, corner.at.y), std::min(low_.z, corner.at.z)};
                high_ = {std::max(high_.x, corner.at.x), std::max(high_.y, corner.at.y), std::max(high_.z, corner.at.z)};
            }
        }
    } catch (...) {
        forget();
        throw;
    }
}

ShownModel::~ShownModel() { forget(); }

void ShownModel::forget() {
    for (const Part& part : parts_) {
        painter_.forget_shape(part.shape);
    }
    for (const std::vector<TextureHandle>* const all : {&pictures_, &reliefs_}) {
        for (const TextureHandle one : *all) {
            if (one != TextureHandle{}) {
                painter_.forget_textures(one);
            }
        }
    }
}

void ShownModel::show(std::span<const Placement> places, std::vector<ShapeGroup>& out, std::span<const std::uint64_t> who, std::span<const Placement> bones, Throws throws) {
    for (Part& part : parts_) {
        part.things.clear();
        for (const Placement& at : places) {
            part.things.push_back({.at = at, .surface = part.surface});
        }
        out.push_back({.shape = part.shape, .things = part.things, .only_shadow = throws == Throws::only_shadow, .textures = part.picture, .who = who, .reliefs = part.relief, .bones = bones, .no_shadow = throws == Throws::nothing});
    }
}

void ShownModel::dress(std::string_view material, std::span<const std::optional<Surface>> each) {
    for (Part& part : parts_) {
        for (std::size_t i = 0; part.material == material && i < std::min(each.size(), part.things.size()); ++i) {
            part.things[i].surface = each[i].value_or(part.surface);
        }
    }
}

}  // namespace engine
