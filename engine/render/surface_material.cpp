#include "engine/render/surface_material.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace engine {

namespace {

void must_fit(const SurfaceMaps<TextureId>& maps) {
    const auto share = [](float number) { return number >= 0 && number <= 1; };
    const auto amount = [](float number) { return number >= 0 && std::isfinite(number); };
    if (!share(maps.rough) || !share(maps.metal) || !share(maps.shade_strength) || !share(maps.opacity) || !share(maps.cut_at) || !share(maps.specular)) {
        throw std::invalid_argument("a material has a share that is not from 0 to 1");
    }
    // A scale below 0 turns bumps to dents. An ior below 1 is that of nothing.
    if (!std::ranges::all_of(maps.glows, amount) || !std::ranges::all_of(maps.specular_colour, amount) || !std::isfinite(maps.normal_scale) || !(maps.ior >= 1) || !std::isfinite(maps.ior)) {
        throw std::invalid_argument("a material has a number that says nothing");
    }
    for (const PictureUse<TextureId>& use : {maps.colour, maps.normals, maps.rough_metal, maps.shade, maps.glow}) {
        if (use.set > 1 || !std::ranges::all_of(use.moved, [](float number) { return std::isfinite(number); })) {
            throw std::invalid_argument("a picture of a material lies nowhere");
        }
    }
}

}  // namespace

void must_fit(const SurfaceMaterial& material) {
    const Surface& s = material.surface;
    for (const float light : {s.red, s.green, s.blue, s.shines[0], s.shines[1], s.shines[2]}) {
        if (!(light >= 0) || !std::isfinite(light)) {
            throw std::invalid_argument("a material has a colour that is none");
        }
    }
    for (const float share : {s.rough, s.metal, s.clear, s.varnish, s.varnish_rough, s.holes}) {
        if (!(share >= 0 && share <= 1)) {
            throw std::invalid_argument("a material has a share that is not from 0 to 1");
        }
    }
    if (material.maps) {
        must_fit(*material.maps);
    }
}

}  // namespace engine
