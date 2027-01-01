#include "engine/render/surface_material.hpp"

#include <cmath>
#include <stdexcept>

namespace engine {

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
}

}  // namespace engine
