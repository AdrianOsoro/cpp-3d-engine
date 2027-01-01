#include "engine/card/worn_maps.hpp"

#include <algorithm>

#include "engine/view/straight_on.hpp"

namespace engine {

MapPictures worn_pictures(const Surface& surface, const SurfaceMaps<TextureId>& maps, const std::array<TextureHandle, 5>& pictures) {
    MapPictures worn{.pictures = pictures, .edges = {}, .both_sides = maps.both_sides, .fades = maps.alpha == SurfaceAlpha::mixed && surface.clear == 0};
    const auto uses = pictures_of(maps);
    for (std::size_t i = 0; i < uses.size(); ++i) {
        worn.edges[i] = pictures[i] != TextureHandle{} ? Textures::edges(uses[i]->across, uses[i]->down) : std::uint8_t{0};  // so that those without a picture share a call
    }
    return worn;
}

WornMaps worn_maps(const SurfaceMaps<TextureId>& maps, const MapPictures& worn) {
    const auto there = [&](std::size_t picture) { return worn.pictures[picture] != TextureHandle{}; };
    WornMaps out{.rough = maps.rough, .metal = maps.metal, .normal_scale = there(1) ? maps.normal_scale : 0, .shade_strength = there(3) ? maps.shade_strength : 0, .glows = maps.glows, .glow_picture = there(4) ? 1.0F : 0.0F};
    const StraightOn mirrors = straight_on(maps.ior, maps.specular, {maps.specular_colour[0], maps.specular_colour[1], maps.specular_colour[2]});
    out.straight = {mirrors.share.x, mirrors.share.y, mirrors.share.z}, out.flat = mirrors.flat;
    out.opacity = maps.opacity;
    out.fades = maps.alpha == SurfaceAlpha::mixed ? 1 : 0;
    out.both_sides = maps.both_sides ? 1 : 0;
    // What is as much there as the cut says is there, also after rounding. A cut at 0 takes nothing away, and then order() counts it as whole.
    out.cut_at = maps.alpha == SurfaceAlpha::cut && maps.cut_at > 0 ? std::max(maps.cut_at - 0.5F / 255, 1e-3F) : 0;
    const auto uses = pictures_of(maps);
    for (std::size_t i = 0; i < uses.size(); ++i) {
        const std::array<float, 6>& m = uses[i]->moved;
        out.moved[2 * i] = {m[0], m[1], m[2], static_cast<float>(uses[i]->set)};
        out.moved[2 * i + 1] = {m[3], m[4], m[5], 0};
    }
    return out;
}

}  // namespace engine
