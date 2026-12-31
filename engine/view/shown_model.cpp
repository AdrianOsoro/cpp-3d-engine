#include "engine/view/shown_model.hpp"

#include <algorithm>

namespace engine {

ShownModel::ShownModel(Painter& painter, const ShapeModel& model) : painter_(painter) {
    must_fit(model);
    pictures_.reserve(model.pictures.size());
    reliefs_.reserve(model.reliefs.size());
    parts_.reserve(model.parts.size());  // so that nothing can fail between keeping a thing and writing down that we did
    try {
        for (const Image& picture : model.pictures) {
            pictures_.push_back(painter.keep_textures({&picture, 1}));
        }
        for (const Relief& relief : model.reliefs) {
            reliefs_.push_back(painter.keep_reliefs({&relief, 1}));
        }
        for (const ShapePart& part : model.parts) {
            const ShapeMaterial& m = model.materials[part.material];
            parts_.push_back({.material = m.name,
                              .shape = painter.keep_shape(part.shape),
                              .picture = m.picture != kNoPicture ? pictures_[m.picture] : TextureHandle{},
                              .relief = m.relief != kNoPicture ? reliefs_[m.relief] : TextureHandle{},
                              .surface = {.red = m.colour[0], .green = m.colour[1], .blue = m.colour[2], .rough = m.rough, .shines = m.glows, .metal = m.metal, .clear = m.clear, .varnish = m.varnish, .varnish_rough = m.varnish_rough, .holes = m.holes},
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
            painter_.forget_textures(one);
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
