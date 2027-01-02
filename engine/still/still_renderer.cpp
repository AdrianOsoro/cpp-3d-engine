#include "engine/still/still_renderer.hpp"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <variant>

#include "engine/base/log.hpp"
#include "engine/render/from_eye.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/packed_texture.hpp"

namespace engine::still {

namespace {

constexpr const char* kLog = "still";

}  // namespace

StillRenderer::StillRenderer(Jobs& jobs, const Rules& rules) : jobs_(jobs), rules_(rules) {}

MeshId StillRenderer::keep(const Shape& mesh) { return meshes_.add(kept_mesh(mesh)); }
MeshId StillRenderer::keep(const Shape& mesh, const ShapeLevels& levels) {
    must_fit(levels, mesh.corners.size());
    return keep(mesh);
}
void StillRenderer::change(MeshId mesh, std::span<const ShapeCorner> corners) {
    KeptMesh* const kept = meshes_.find(mesh);
    if (kept == nullptr) {
        log_warning(kLog, "a mesh that is not there was to change");
        return;
    }
    if (corners.size() != kept->shape.corners.size()) {
        throw std::invalid_argument("a mesh has as many corners as before when it changes");
    }
    Shape changed = kept->shape;
    changed.corners.assign(corners.begin(), corners.end());
    *kept = kept_mesh(std::move(changed));
}
void StillRenderer::forget(MeshId mesh) {
    if (!meshes_.remove(mesh)) {
        log_warning(kLog, "a mesh that is not there was forgotten");
    }
}
MaterialId StillRenderer::keep(const SurfaceMaterial& material) {
    must_fit(material);
    return materials_.add(material);
}
void StillRenderer::change(MaterialId material, const SurfaceMaterial& to) {
    must_fit(to);
    if (SurfaceMaterial* const kept = materials_.find(material)) {
        *kept = to;
    } else {
        log_warning(kLog, "a material that is not there was to change");
    }
}
void StillRenderer::forget(MaterialId material) {
    if (!materials_.remove(material)) {
        log_warning(kLog, "a material that is not there was forgotten");
    }
}
TextureId StillRenderer::keep(const Image& colours) { return pictures_kept_.add(std::make_shared<const KeptPicture>(colours)); }
TextureId StillRenderer::keep(const Relief& relief) { return pictures_kept_.add(std::make_shared<const KeptPicture>(relief)); }
TextureId StillRenderer::keep(const NumberImage& numbers) { return pictures_kept_.add(std::make_shared<const KeptPicture>(numbers)); }
TextureId StillRenderer::keep(const PackedTexture& packed) { return std::visit([this](const auto& picture) { return keep(picture); }, plain(packed)); }
void StillRenderer::change_picture(TextureId texture, PictureOf to) {
    if (PictureOf* const kept = pictures_kept_.find(texture); kept != nullptr && (*kept)->kind() == to->kind()) {
        *kept = std::move(to);
    } else {
        log_warning(kLog, "a picture that is not there, or is of another kind, was to change");
    }
}
void StillRenderer::change(TextureId texture, const Image& to) { change_picture(texture, std::make_shared<const KeptPicture>(to)); }
void StillRenderer::change(TextureId texture, const Relief& to) { change_picture(texture, std::make_shared<const KeptPicture>(to)); }
void StillRenderer::change(TextureId texture, const NumberImage& to) { change_picture(texture, std::make_shared<const KeptPicture>(to)); }
void StillRenderer::change(TextureId texture, const PackedTexture& to) {
    std::visit([&](const auto& picture) { change(texture, picture); }, plain(to));
}
void StillRenderer::forget(TextureId texture) {
    if (!pictures_kept_.remove(texture)) {
        log_warning(kLog, "a picture that is not there was forgotten");
    }
}

Made StillRenderer::made_of(const SurfaceMaterial& material) const {
    const auto picture = [&](TextureId id, KeptPicture::Kind kind) {
        const PictureOf* const kept = pictures_kept_.find(id);
        return kept != nullptr && (*kept)->kind() == kind ? *kept : PictureOf{};
    };
    Made made{.surface = material.surface, .colour = picture(material.colour, KeptPicture::Kind::colours), .relief = picture(material.relief, KeptPicture::Kind::relief)};
    if (material.maps) {
        const SurfaceMaps<TextureId>& from = *material.maps;
        const auto used = [&](const PictureUse<TextureId>& use, KeptPicture::Kind kind) {
            return PictureUse<PictureOf>{.picture = picture(use.picture, kind), .set = use.set, .moved = use.moved, .across = use.across, .down = use.down};
        };
        using enum KeptPicture::Kind;
        made.maps = SurfaceMaps<PictureOf>{.colour = used(from.colour, colours), .normals = used(from.normals, numbers), .rough_metal = used(from.rough_metal, numbers), .shade = used(from.shade, numbers), .glow = used(from.glow, colours),
                                           .rough = from.rough, .metal = from.metal, .glows = from.glows, .normal_scale = from.normal_scale, .shade_strength = from.shade_strength, .alpha = from.alpha, .opacity = from.opacity, .cut_at = from.cut_at,
                                           .both_sides = from.both_sides, .ior = from.ior, .specular = from.specular, .specular_colour = from.specular_colour};
    }
    return made;
}

void StillRenderer::fill(World& world, const Snapshot& snapshot, const View& view, std::vector<Made>& made) const {
    const Place eye = view.camera.eye;
    const auto is_hidden = [&](std::size_t i) { return (snapshot.flags()[i].shown_to & view.sees) == 0; };
    const auto place_of = [&](std::size_t i) {
        const Place at = snapshot.places()[i];
        return std::tuple(at.x, at.y, at.z);
    };
    std::vector<std::tuple<double, double, double>> in_picture_only, hidden_there;
    for (std::size_t i = 0; i < snapshot.size(); ++i) {
        if (snapshot.flags()[i].no_shadow) {
            (is_hidden(i) ? hidden_there : in_picture_only).push_back(place_of(i));
        }
    }
    std::ranges::sort(in_picture_only);
    std::ranges::sort(hidden_there);
    made.reserve(snapshot.size());  // the world keeps pointers into it
    std::size_t missing = 0;
    for (std::size_t i = 0; i < snapshot.size(); ++i) {
        const KeptMesh* const mesh = meshes_.find(snapshot.meshes()[i]);
        if (mesh == nullptr) {
            ++missing;
            continue;
        }
        if (snapshot.flags()[i].only_shadow && std::ranges::binary_search(in_picture_only, place_of(i))) {
            continue;  // a simple mesh that throws the shadow of a fine one: here the fine one throws its own
        }
        if (is_hidden(i) && snapshot.flags()[i].no_shadow) {
            continue;
        }
        const bool stands_for_hidden = snapshot.flags()[i].only_shadow && std::ranges::binary_search(hidden_there, place_of(i));
        const SurfaceMaterial* const material = materials_.find(snapshot.materials()[i]);
        made.push_back(made_of(material != nullptr ? *material : SurfaceMaterial{}));
        world.add(*mesh, from_eye(snapshot.places()[i], snapshot.turns()[i], snapshot.sizes()[i], eye), {&made.back(), 1}, snapshot.bones_of(i), !is_hidden(i) && !stands_for_hidden);
    }
    if (missing > 0) {
        log_warning(kLog, "{} things are not in the picture, for their meshes are not there", missing);
    }
    for (const Lamp& lamp : snapshot.lamps()) {
        world.add(lamp, eye, rules_.lamps_end);
    }
}

void StillRenderer::draw(const Snapshot& snapshot, std::span<const View> views) {
    snapshot.must_take({});
    tell_unmet(views, {.cut = true, .passed = true});  // each picture stands by itself, and its eye has had all the time it needs
    const Daylight& day = snapshot.day ? *snapshot.day : afternoon();
    for (const View& view : views) {
        if (!can_draw(view)) {
            log_warning(kLog, "a view cannot be drawn: it has no size or looks nowhere");
            continue;
        }
        std::vector<Made> made;
        World world;
        fill(world, snapshot, view, made);
        world.finish(day.glowing);
        Still still = finished(world, day, view.exposure, view.camera, view.width, view.height, rules_, jobs_);
        if (!snapshot.puffs().empty()) {
            still.left_out.insert("smoke, fire and dust");
        }
        if (!snapshot.waters().empty()) {
            still.left_out.insert("water: where it is, one sees the ground under it");
        }
        pictures_.insert_or_assign(view.id, std::move(still));
    }
}

const Still& StillRenderer::picture(ViewId view) const { return pictures_.at(view); }

Still finished(const World& world, const Daylight& day, const std::optional<EyeRules>& eye, const Camera& camera, int width, int height, const Rules& rules, Jobs& jobs) {
    const auto start = std::chrono::steady_clock::now();
    const Beyond beyond(day, rules.even_light);
    Still out{.light = trace(world, beyond, camera, width, height, rules, jobs), .exposure = day.exposure, .left_out = world.left_out(), .triangles = world.triangles(), .lamps = world.sources().size()};
    if (eye) {
        out.exposure *= eye_used_to(out.light, day.exposure, *eye);
    }
    for (const std::string_view one : always_left_out()) {
        out.left_out.emplace(one);
    }
    out.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return out;
}

}  // namespace engine::still
