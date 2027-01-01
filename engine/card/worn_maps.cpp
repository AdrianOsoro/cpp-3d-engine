#include "engine/card/worn_maps.hpp"

namespace engine {

MapPictures worn_pictures(const SurfaceMaps<TextureId>& maps, const std::array<TextureHandle, 5>& pictures) {
    MapPictures worn{.pictures = pictures, .edges = {}};
    const auto uses = pictures_of(maps);
    for (std::size_t i = 0; i < uses.size(); ++i) {
        worn.edges[i] = pictures[i] != TextureHandle{} ? Textures::edges(uses[i]->across, uses[i]->down) : std::uint8_t{0};  // so that those without a picture share a call
    }
    return worn;
}

WornMaps worn_maps(const SurfaceMaps<TextureId>& maps, const MapPictures& worn) {
    const auto there = [&](std::size_t picture) { return worn.pictures[picture] != TextureHandle{}; };
    WornMaps out{.rough = maps.rough, .metal = maps.metal, .normal_scale = there(1) ? maps.normal_scale : 0, .shade_strength = there(3) ? maps.shade_strength : 0, .glows = maps.glows, .glow_picture = there(4) ? 1.0F : 0.0F};
    const auto uses = pictures_of(maps);
    for (std::size_t i = 0; i < uses.size(); ++i) {
        const std::array<float, 6>& m = uses[i]->moved;
        out.moved[2 * i] = {m[0], m[1], m[2], static_cast<float>(uses[i]->set)};
        out.moved[2 * i + 1] = {m[3], m[4], m[5], 0};
    }
    return out;
}

}  // namespace engine
