// How each stuff looks: its picture, its colour, how rough and how metal it is; and the same after rain.
#pragma once

#include <array>
#include <map>
#include <vector>

#include "engine/render/renderer.hpp"
#include "engine/tools/smooth_street/ground_paint.hpp"
#include "engine/tools/smooth_street/pictures.hpp"
#include "engine/tools/smooth_street/rooms.hpp"
#include "engine/tools/smooth_street/scans.hpp"
#include "engine/tools/smooth_street/stuffs.hpp"

namespace street {

struct StuffLook {
    Cover cover = Cover::plain;
    std::array<float, 3> colour{1, 1, 1};  // of a screen, 0 to 1, as one reads it off a picture of the place
    float rough = 0.9F, metal = 0;
    std::array<float, 3> shines{};         // in the evening: light of its own, linear
    float clear = 0, holes = 0;
    bool veil = false;                     // lies over something else, which one sees as far as its picture lets through
    float always = 0;                      // how much of that light is there by day, too: shops leave it on
    bool lies_open = false;                // the rain reaches it, and it lies flat enough to stay wet
};
const StuffLook& look_of(Stuff stuff);

struct Weather {
    bool wet = false;
    float evening = 0;  // 0: by day; 1: all that has lamps in it shines
};
engine::Surface surface_of(Stuff stuff, const Weather& weather);

// Keeps the materials in a renderer, and their pictures. The renderer has to stay as long as this.
// The materials in a renderer: painted by program, and where there are scans of real surfaces made from both.
class Looks {
public:
    Looks(engine::Renderer& renderer, const Weather& weather, const Scans& scans, const std::vector<GroundPicture>& ground);
    ~Looks();
    Looks(const Looks&) = delete;
    Looks& operator=(const Looks&) = delete;
    engine::MaterialId material(Stuff stuff) const { return materials_[static_cast<std::size_t>(stuff)]; }
    engine::MaterialId material(Stuff stuff, int tile) const;  // of the ground in that tile
    void set(const Weather& weather);

private:
    struct Papers {  // one cover's pictures
        engine::TextureId colour{}, relief{}, glow{}, normals{}, arm{};
        float times = 1;  // a picture of a scan fits so many times into one of the cover
    };
    struct Tile {
        engine::TextureId colour{}, arm{};
        std::map<Stuff, engine::MaterialId> materials;
    };
    void keep_scanned(Papers& to, Cover cover, const engine::Covering* made, const Scans& scans);
    engine::SurfaceMaterial whole(Stuff stuff, const Weather& weather) const;
    void paint_palette(const Weather& weather);
    engine::SurfaceMaterial whole(Stuff stuff, const Weather& weather, int number, const Tile& tile) const;

    engine::Renderer& renderer_;
    std::array<Papers, kCovers> papers_{};
    std::map<int, Tile> tiles_;
    engine::TextureId puddles_{};
    Papers palette_;
    float palette_glows_ = 0;
    std::array<engine::MaterialId, kStuffs> materials_{};
};

}  // namespace street
