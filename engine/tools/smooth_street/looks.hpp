// How each stuff looks: its picture, its colour, how rough and how metal it is; and the same after rain.
#pragma once

#include <array>
#include <optional>

#include "engine/render/renderer.hpp"
#include "engine/tools/smooth_street/pictures.hpp"
#include "engine/tools/smooth_street/stuffs.hpp"

namespace street {

struct StuffLook {
    Cover cover = Cover::plain;
    std::array<float, 3> colour{1, 1, 1};  // of a screen, 0 to 1, as one reads it off a picture of the place
    float rough = 0.9F, metal = 0;
    std::array<float, 3> shines{};         // in the evening: light of its own, linear
    float clear = 0, holes = 0;
    bool lies_open = false;                // the rain reaches it, and it lies flat enough to stay wet
};
const StuffLook& look_of(Stuff stuff);

struct Weather {
    bool wet = false;
    float evening = 0;  // 0: by day; 1: all that has lamps in it shines
};
engine::Surface surface_of(Stuff stuff, const Weather& weather);

// Keeps the materials in a renderer, and their pictures. The renderer has to stay as long as this.
class Looks {
public:
    Looks(engine::Renderer& renderer, const Weather& weather);
    ~Looks();
    Looks(const Looks&) = delete;
    Looks& operator=(const Looks&) = delete;
    engine::MaterialId material(Stuff stuff) const { return materials_[static_cast<std::size_t>(stuff)]; }
    void set(const Weather& weather);

private:
    engine::SurfaceMaterial whole(Stuff stuff, const Weather& weather) const;
    engine::Renderer& renderer_;
    std::array<engine::TextureId, kCovers> colours_{}, reliefs_{};
    std::array<engine::MaterialId, kStuffs> materials_{};
};

}  // namespace street
