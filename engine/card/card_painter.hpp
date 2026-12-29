// The Painter that uses the graphics card. All meshes lie in a few large buffers, so a picture of thousands of sections
// takes a handful of draw calls: a list of what to draw goes to the card, and one call for each buffer and layer runs it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "engine/card/card.hpp"
#include "engine/draw/flat.hpp"
#include "engine/platform/screen.hpp"
#include "engine/view/sun_view.hpp"

namespace engine {

struct CardNumbers {
    std::size_t triangles = 0, sections = 0, commands = 0, calls = 0;  // of the last picture
    std::size_t mesh_bytes = 0, reserved_bytes = 0;                    // on the card, for all meshes kept
    std::size_t shadow_maps = 0, shadow_triangles = 0;                 // drawn anew for the last picture
    std::size_t shadow_bytes = 0;                                      // on the card, for all maps
};

// How a picture drawn with fewer pixels is made as large as it should be: by mixing neighbours, or by AMD's FSR 1, which keeps
// edges sharp. A new way is added in enlarger.cpp.
enum class Enlarge : std::uint8_t { linear, fsr1 };

struct BoxEdges {  // of a cell, or of a shape within one
    Place low, high;
};

class CardPainter : public Painter {
public:
    // `samples` is 1, 2, 4 or 8: how many points of each pixel are looked at along edges, which makes them smooth.
    CardPainter(Card& card, int width, int height, int samples = 4);
    ~CardPainter() override;

    void use_materials(std::span<const Material> materials) override;
    // The mesh is copied at once to where the card can fetch it, and is there for the next picture. Whoever loads a world
    // decides how much to hand over in one frame.
    MeshHandle keep(const Mesh& mesh) override;
    void forget(MeshHandle mesh) override;
    void draw(const Camera& camera, std::span<const DrawItem> items) override;  // does not wait for the card

    void resize(int width, int height);
    int width() const;
    int height() const;
    // Draws the scene with this share of the pixels each way, 0.5 to 1, and makes it larger afterwards. What lies on
    // top is always drawn at full size. At 1 nothing is enlarged and `how` does not matter.
    void draw_share(double share, Enlarge how = Enlarge::fsr1);
    double share() const;
    int scene_width() const;  // how many pixels the scene is drawn with
    int scene_height() const;
    // What to draw besides, in all pictures from now on until told otherwise. It is copied.
    void put_on_top(const Flat& flat);
    // Shadows of the sun, from now on. Without this call there are none, and nothing is kept for them.
    void draw_shadows(ShadowQuality quality);
    // What may throw a shadow in the next pictures: everything round the eye that has a mesh, seen or not, in the same detail
    // in which it is drawn. `coarser` is the same, but what lies wholly within coarse_casters_within() metres of the eye may
    // be coarser: it serves only for shadows on land further away, and saves the card most of the work.
    void throw_shadows(std::span<const DrawItem> casters, std::span<const DrawItem> coarser);
    double coarse_casters_within() const;
    void show_edges(const std::optional<BoxEdges>& edges);
    std::vector<std::uint8_t> rgb();     // of the last picture, three bytes a pixel from the top left. Waits for the card
    const CardNumbers& numbers() const;

private:
    friend class SdlWindow;  // puts the picture on the screen
    friend class Shadows;
    struct Parts;
    std::unique_ptr<Parts> parts_;
};

}  // namespace engine
