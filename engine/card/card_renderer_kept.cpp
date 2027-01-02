// What a CardRenderer keeps for a game: meshes, pictures and materials, and which pictures each material wears.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

#include "engine/base/must.hpp"
#include "engine/card/card_renderer_inside.hpp"
#include "engine/card/worn_maps.hpp"

namespace engine {

namespace {

// What the card refuses is no mistake of the game's, and it may go on with less.
template <typename Make>
auto with_room(const Make& make) {
    try {
        return make();
    } catch (const std::runtime_error& error) {
        throw NoRoom(std::string("the graphics card has no room for more: ") + error.what());
    }
}

}  // namespace

MeshId CardRenderer::keep(const Shape& mesh) {
    return with_room([&] { return static_cast<MeshId>(inside_->parts.shapes->keep(mesh)); });
}
MeshId CardRenderer::keep(const Shape& mesh, const ShapeLevels& levels) {
    return with_room([&] { return static_cast<MeshId>(inside_->parts.shapes->keep(mesh, levels)); });
}
void CardRenderer::change(MeshId mesh, std::span<const ShapeCorner> corners) {
    const Shapes::Kept* const kept = inside_->parts.shapes->find(handle_of(mesh));
    if (!ENGINE_SHOULD(kept != nullptr)) {
        return;
    }
    if (kept->skin.corners) {
        throw std::invalid_argument("the corners of a mesh that bends with bones are moved by those");
    }
    if (corners.size() != kept->many) {
        throw std::invalid_argument("a mesh has " + std::to_string(kept->many) + " corners and is to get " + std::to_string(corners.size()));
    }
    for (const ShapeCorner& corner : corners) {
        if (!std::isfinite(dot(corner.at, corner.at) + dot(corner.normal, corner.normal))) {
            throw std::invalid_argument("a mesh is to get a corner that lies nowhere");
        }
    }
    inside_->parts.shapes->change(handle_of(mesh), corners);
}
void CardRenderer::forget(MeshId mesh) { inside_->parts.shapes->forget(handle_of(mesh)); }

MaterialId CardRenderer::keep(const SurfaceMaterial& material) {
    must_fit(material);
    inside_->read_maps_of(material);
    const MaterialId id = inside_->materials.add(material);
    inside_->tell(id, material);
    return id;
}
void CardRenderer::change(MaterialId material, const SurfaceMaterial& to) {
    must_fit(to);
    SurfaceMaterial* const kept = inside_->materials.find(material);
    if (ENGINE_SHOULD(kept != nullptr)) {
        inside_->read_maps_of(to);
        *kept = to;
        inside_->tell(material, to);
    }
}
void CardRenderer::forget(MaterialId material) {
    if (ENGINE_SHOULD(inside_->materials.remove(material))) {
        ++inside_->parts.changes;  // another one may get its number
        inside_->pictures_found = false;
    }
}

TextureId CardRenderer::keep(const Image& colours) {
    return with_room([&] { return static_cast<TextureId>(inside_->parts.shapes->textures().keep(std::span(&colours, 1))); });
}
TextureId CardRenderer::keep(const Relief& relief) {
    return with_room([&] { return static_cast<TextureId>(inside_->parts.shapes->textures().keep(std::span(&relief, 1))); });
}
TextureId CardRenderer::keep(const NumberImage& numbers) {
    return with_room([&] { return static_cast<TextureId>(inside_->parts.shapes->textures().keep(numbers)); });
}
TextureId CardRenderer::keep(const PackedTexture& packed) {
    return with_room([&] { return static_cast<TextureId>(inside_->parts.shapes->textures().keep(packed)); });
}
void CardRenderer::change(TextureId texture, const Image& to) {
    inside_->parts.changes += ENGINE_SHOULD(inside_->parts.shapes->textures().change(handle_of(texture), std::span(&to, 1))) ? 1U : 0U;
}
void CardRenderer::change(TextureId texture, const Relief& to) {
    inside_->parts.changes += ENGINE_SHOULD(inside_->parts.shapes->textures().change(handle_of(texture), std::span(&to, 1))) ? 1U : 0U;
}
void CardRenderer::change(TextureId texture, const NumberImage& to) {
    inside_->parts.changes += ENGINE_SHOULD(inside_->parts.shapes->textures().change(handle_of(texture), to)) ? 1U : 0U;
}
void CardRenderer::change(TextureId texture, const PackedTexture& to) {
    inside_->parts.changes += ENGINE_SHOULD(inside_->parts.shapes->textures().change(handle_of(texture), to)) ? 1U : 0U;
}
void CardRenderer::forget(TextureId texture) {
    inside_->parts.shapes->textures().forget(handle_of(texture));
    inside_->pictures_found = false;
}

void CardRenderer::Inside::read_maps_of(const SurfaceMaterial& material) {
    if (material.maps) {
        with_room([&] { parts.read_maps(); });
    }
}

TextureHandle CardRenderer::Inside::texture_of(TextureId texture, KeptTextures::Kind kind) const {
    if (texture == TextureId{}) {
        return {};
    }
    const KeptTextures* const kept = parts.shapes->textures().find(handle_of(texture));
    return ENGINE_SHOULD(kept != nullptr && kept->kind == kind) ? handle_of(texture) : TextureHandle{};
}

void CardRenderer::Inside::tell(MaterialId id, const SurfaceMaterial& material) {
    const std::uint32_t number = number_of(id);
    wears.resize(std::max<std::size_t>(wears.size(), number + std::size_t{1}));
    Wears& own = wears[number];
    const Pictures pictures = material.maps ? pictures_of(material) : Pictures{handle_of(material.colour), handle_of(material.relief)};
    parts.changes += put(number, material, pictures) ? 1U : 0U;
    if (own.id != id || own.pictures != pictures) {
        own = {.id = id, .pictures = pictures};
        pictures_found = false;
    }
}

CardRenderer::Inside::Pictures CardRenderer::Inside::pictures_of(const SurfaceMaterial& material) const {
    if (!material.maps) {
        return {texture_of(material.colour, KeptTextures::Kind::colours), texture_of(material.relief, KeptTextures::Kind::relief)};
    }
    using Kind = KeptTextures::Kind;
    constexpr std::array kKinds{Kind::colours, Kind::normals, Kind::shares, Kind::shares, Kind::colours};
    const auto uses = engine::pictures_of(*material.maps);
    std::array<TextureHandle, kKinds.size()> there{};
    for (std::size_t i = 0; i < there.size(); ++i) {
        there[i] = texture_of(uses[i]->picture, kKinds[i]);
    }
    return {.maps = worn_pictures(material.surface, *material.maps, there)};
}

bool CardRenderer::Inside::put(std::uint32_t number, const SurfaceMaterial& material, const Pictures& pictures) {
    if (!pictures.maps) {
        return parts.shapes->worn().change(number, material.surface);
    }
    const WornMaps maps = worn_maps(*material.maps, *pictures.maps);
    return parts.shapes->worn().change(number, material.surface, &maps);
}

// Which pictures are still there, and which materials wear the same.
void CardRenderer::Inside::find_pictures() {
    if (std::exchange(pictures_found, true)) {
        return;
    }
    listed_at.reset();
    std::vector<Pictures> all{Pictures{}};
    for (std::uint32_t number = 0; number < wears.size(); ++number) {
        Wears& one = wears[number];
        const SurfaceMaterial* const material = materials.find(one.id);
        one = material == nullptr ? Wears{} : Wears{.id = one.id, .pictures = pictures_of(*material)};
        if (one.pictures.maps) {  // one that is gone is as if it had never been asked for, and the card is told so with the other numbers
            parts.changes += put(number, *material, one.pictures) ? 1U : 0U;
        }
        all.push_back(one.pictures);
    }
    std::ranges::sort(all);
    all.erase(std::ranges::unique(all).begin(), all.end());
    for (Wears& one : wears) {
        one.rank = static_cast<std::uint32_t>(std::ranges::lower_bound(all, one.pictures) - all.begin());
    }
}

// One number for the holes that let the sun through. What stays keeps its shadow until this is another one.
std::uint64_t CardRenderer::Inside::holes_of(std::uint32_t number, const Pictures& pictures) const {
    const TextureHandle colour = pictures.maps ? pictures.maps->pictures[0] : pictures.colour;
    const KeptTextures* const kept = parts.shapes->textures().find(colour);
    const WornSurfaces& worn = parts.shapes->worn();
    const std::uint64_t cut = pictures.maps ? mixed_bytes(pictures.maps->edges[0], std::as_bytes(worn.all_maps().subspan(number, 1))) : std::bit_cast<std::uint32_t>(worn.all()[number].holes);
    return mixed(mixed(cut, static_cast<std::uint32_t>(colour)), kept != nullptr ? kept->changes : 0);
}

}  // namespace engine
