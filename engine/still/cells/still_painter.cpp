#include "engine/still/cells/still_painter.hpp"

#include <algorithm>
#include <array>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

#include "engine/base/log.hpp"
#include "engine/render/from_eye.hpp"
#include "engine/still/still_renderer.hpp"
#include "engine/view/lit_cells.hpp"
#include "engine/voxel/mesh.hpp"

namespace engine::still {

namespace {

constexpr float kOfCell = 1.0F / 16;  // in what the corners of a Mesh are counted
constexpr std::array kAll{Layer::solid, Layer::cut_out, Layer::see_through, Layer::water};

Made made_of(const Material& material, const std::optional<Vec3>& glow) {
    Made made{.surface = {.red = material.red, .green = material.green, .blue = material.blue, .rough = material.rough, .metal = material.metal, .clear = 1 - std::clamp(material.opacity, 0.0F, 1.0F)}};
    if (material.glows) {
        made.surface = {.red = 0, .green = 0, .blue = 0, .rough = 1, .shines = {material.red, material.green, material.blue}};
        made.lights = glow;
    }
    return made;
}

void add_rectangle(KeptMesh& out, const std::array<Vec3, 4>& corners, Vec3 normal, std::uint16_t look) {
    const auto first = static_cast<std::uint32_t>(out.shape.corners.size());
    for (const Vec3 at : corners) {
        out.shape.corners.push_back({.at = at, .normal = normal});
    }
    for (const std::uint32_t i : {0U, 1U, 2U, 0U, 2U, 3U}) {
        out.shape.triangles.push_back(first + i);
    }
    out.looks.push_back(look), out.looks.push_back(look);
}

}  // namespace

struct StillPainter::Notes {
    std::set<std::string> left_out;
    std::vector<Made> made;
};

void StillPainter::use_materials(std::span<const Material> materials) { materials_.assign(materials.begin(), materials.end()); }
void StillPainter::light_cells(const LitCellsNews& news) { cell_glow_ = news.sections == Int3{} ? std::nullopt : std::optional(news.glow); }

MeshHandle StillPainter::keep(const Mesh& mesh) {
    KeptMesh kept;
    for (const Layer layer : kAll) {
        const std::span<const Vertex> corners = mesh.layer(layer);
        for (std::size_t i = 0; i + 3 < corners.size(); i += 4) {
            std::array<Vec3, 4> at;
            for (std::size_t k = 0; k < 4; ++k) {
                const Vertex& one = corners[i + k];
                at[k] = Vec3{static_cast<float>(one.x()), static_cast<float>(one.y()), static_cast<float>(one.z())} * kOfCell;
            }
            if (layer == Layer::cut_out) {
                has_holes_.insert(corners[i].material());
            }
            add_rectangle(kept, at, unit(cross(at[1] - at[0], at[2] - at[0])), corners[i].material());
        }
    }
    const auto handle = static_cast<MeshHandle>(next_++);
    meshes_.emplace(handle, std::move(kept));
    return handle;
}

ModelHandle StillPainter::keep_model(const BoxModel& model) {
    must_fit(model);
    KeptBoxes kept{.parts = std::vector<KeptMesh>(model.parts.size()), .palette = {}, .colours = model.colours, .variants = model.variants};
    for (const Material& material : model.palette) {
        kept.palette.push_back(made_of(material, {}));
    }
    for (const ModelBox& box : model.boxes) {
        for (const Side side : kSides) {
            // Two directions along the side, so that right x up looks out.
            const int axis = axis_of(side);
            const bool high = is_positive(side);
            const auto place = [&](int which, bool upper) { return which == 0 ? (upper ? box.high.x : box.low.x) : which == 1 ? (upper ? box.high.y : box.low.y) : (upper ? box.high.z : box.low.z); };
            std::array<Vec3, 4> at;
            for (std::size_t k = 0; k < 4; ++k) {
                const bool right = k == 1 || k == 2, up = k >= 2;
                std::array<float, 3> corner{};
                corner[static_cast<std::size_t>(axis)] = place(axis, high);
                corner[static_cast<std::size_t>((axis + 1) % 3)] = place((axis + 1) % 3, high ? right : up);
                corner[static_cast<std::size_t>((axis + 2) % 3)] = place((axis + 2) % 3, high ? up : right);
                at[k] = {corner[0], corner[1], corner[2]};
            }
            const float out = high ? 1.0F : -1.0F;
            add_rectangle(kept.parts[box.part], at, {axis == 0 ? out : 0, axis == 1 ? out : 0, axis == 2 ? out : 0}, box.colour[index_of(side)]);
        }
    }
    const auto handle = static_cast<ModelHandle>(next_++);
    models_.emplace(handle, std::move(kept));
    return handle;
}

ShapeHandle StillPainter::keep_shape(const Shape& shape) {
    const auto handle = static_cast<ShapeHandle>(next_++);
    shapes_.emplace(handle, kept_mesh(shape));
    return handle;
}
void StillPainter::change_shape(ShapeHandle shape, std::span<const ShapeCorner> corners) {
    KeptMesh& kept = shapes_.at(shape);
    if (corners.size() != kept.shape.corners.size()) {
        throw std::invalid_argument("a shape has as many corners as before when it changes");
    }
    kept.shape.corners.assign(corners.begin(), corners.end());  // which of them are one stays as it was
}

TextureHandle StillPainter::keep_textures(std::span<const Image> images) {
    const auto handle = static_cast<TextureHandle>(next_++);
    std::ranges::for_each(images, [&](const Image& image) { pictures_[handle].push_back(std::make_shared<const KeptPicture>(image)); });
    return handle;
}
TextureHandle StillPainter::keep_reliefs(std::span<const Relief> reliefs) {
    const auto handle = static_cast<TextureHandle>(next_++);
    std::ranges::for_each(reliefs, [&](const Relief& relief) { pictures_[handle].push_back(std::make_shared<const KeptPicture>(relief)); });
    return handle;
}

void StillPainter::add_land(World& world, Place eye, std::span<const DrawItem> items, std::span<const DrawItem> beyond_view, Notes& notes) const {
    for (std::size_t i = 0; i < materials_.size(); ++i) {
        Made made = made_of(materials_[i], cell_glow_);
        if (has_holes_.contains(static_cast<std::uint16_t>(i)) && !materials_[i].glows) {
            made.surface.clear = 0;
            made.maps = SurfaceMaps<PictureOf>{.colour = {}, .normals = {}, .rough_metal = {}, .shade = {}, .glow = {}, .rough = materials_[i].rough, .metal = materials_[i].metal, .alpha = SurfaceAlpha::mixed, .opacity = std::clamp(materials_[i].opacity, 0.0F, 1.0F), .both_sides = true};
        }
        notes.made.push_back(std::move(made));
    }
    std::set<std::tuple<MeshHandle, double, double, double>> there;  // one piece of land may be in both
    std::vector<bool> worn(materials_.size());
    const auto add = [&](const DrawItem& item) {
        const auto found = meshes_.find(item.mesh);
        if (found == meshes_.end() || found->second.shape.triangles.empty() || !there.emplace(item.mesh, item.corner.x, item.corner.y, item.corner.z).second) {
            return;
        }
        if (std::ranges::any_of(found->second.looks, [&](std::uint16_t look) { return look >= materials_.size(); })) {
            throw std::invalid_argument("land wears a material that nobody has told of");
        }
        for (const std::uint16_t look : found->second.looks) {
            worn[look] = true;
        }
        world.add(found->second, from_eye(item.corner, {}, Vec3{1, 1, 1} * item.cell, eye), notes.made);
    };
    std::ranges::for_each(items, add);
    std::ranges::for_each(beyond_view, add);
    if (!there.empty()) {
        notes.left_out.insert("the small differences in brightness from cell to cell");
    }
    for (std::size_t i = 0; i < materials_.size(); ++i) {
        if (worn[i] && materials_[i].pattern != 0) {
            notes.left_out.insert("patterns on cells, such as bricks: they have their plain colour");
        }
        if (worn[i] && has_holes_.contains(static_cast<std::uint16_t>(i))) {
            notes.left_out.insert("the single holes in leaves and bars of cells: they let as much through, but evenly");
        }
        if (worn[i] && materials_[i].water != 0) {
            notes.left_out.insert("waves on cells of water: each face of them is a pane in its colour");
        }
    }
}

void StillPainter::add_models(World& world) const {
    for (const ModelGroup& group : model_groups_) {
        const KeptBoxes& kept = models_.at(group.model);
        if (group.placements.size() != group.variants.size() * kept.parts.size()) {
            throw std::invalid_argument("a group of models does not fit its model");
        }
        for (std::size_t i = 0; i < group.placements.size(); ++i) {
            const KeptMesh& part = kept.parts[i % kept.parts.size()];
            if (!part.shape.triangles.empty()) {
                const std::size_t row = group.variants[i / kept.parts.size()] % kept.variants * kept.colours;
                world.add(part, group.placements[i], std::span(kept.palette).subspan(row, kept.colours));
            }
        }
    }
}

void StillPainter::add_shapes(World& world, std::vector<Made>& made) const {
    std::size_t many = 0;
    std::set<std::tuple<float, float, float>> in_picture_only;
    const auto place_of = [](const ShapeThing& thing) { return std::tuple(thing.at.m[3], thing.at.m[7], thing.at.m[11]); };
    for (const ShapeGroup& group : shape_groups_) {
        many += group.things.size();
        for (std::size_t i = 0; group.no_shadow && i < group.things.size(); ++i) {
            in_picture_only.insert(place_of(group.things[i]));
        }
    }
    made.reserve(many);  // the world keeps pointers into it
    const auto picture = [&](TextureHandle handle, std::uint32_t layer) {
        const auto found = pictures_.find(handle);
        return found != pictures_.end() && layer < found->second.size() ? found->second[layer] : PictureOf{};
    };
    for (const ShapeGroup& group : shape_groups_) {
        const auto found = shapes_.find(group.shape);
        if (found == shapes_.end()) {
            log_warning("still", "{} things are not in the picture, for their shape is not there", group.things.size());
            continue;
        }
        const std::size_t bones = group.things.empty() ? 0 : group.bones.size() / group.things.size();
        for (std::size_t i = 0; i < group.things.size(); ++i) {
            if (group.only_shadow && in_picture_only.contains(place_of(group.things[i]))) {
                continue;  // a simple shape that throws the shadow of a fine one: here the fine one throws its own
            }
            made.push_back({.surface = group.things[i].surface, .colour = picture(group.textures, group.layer), .relief = picture(group.reliefs, group.layer)});
            world.add(found->second, group.things[i].at, {&made.back(), 1}, group.bones.subspan(i * bones, bones));
        }
    }
}

Still StillPainter::still(const Camera& camera, std::span<const DrawItem> items, std::span<const DrawItem> beyond_view, int width, int height, const Rules& rules, Jobs& jobs) const {
    World world;
    Notes notes;
    std::vector<Made> made;
    add_land(world, camera.eye, items, beyond_view, notes);
    add_models(world);
    add_shapes(world, made);
    for (const Lamp& lamp : lamps_) {
        world.add(lamp, camera.eye, rules.lamps_end);
    }
    world.finish(day_.glowing);
    Still out = finished(world, day_, eye_, camera, width, height, rules, jobs);
    out.left_out.merge(notes.left_out);
    if (!puffs_.empty()) {
        out.left_out.insert("smoke, fire and dust");
    }
    return out;
}

}  // namespace engine::still
