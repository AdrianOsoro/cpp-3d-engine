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

namespace engine {

struct CardNumbers {
    std::size_t triangles = 0, sections = 0, commands = 0, calls = 0;  // of the last picture
    double listing = 0, sending = 0, recording = 0, handing_in = 0;    // seconds of the processor's time for the last picture
    std::size_t mesh_bytes = 0, reserved_bytes = 0;                    // on the card, for all meshes kept
};

// How a picture drawn with fewer pixels is made as large as it should be: by mixing neighbours, or by AMD's FSR 1, which keeps
// edges sharp. A new way is added in enlarger.cpp.
enum class Enlarge : std::uint8_t { linear, fsr1 };

// What makes edges smooth besides the samples of each pixel, or instead of them.
enum class Smooth : std::uint8_t {
    nothing,
    picture,  // mixes along the edges of the finished picture
    time,     // mixes each picture with those before. Always with one sample, and it makes a picture with fewer pixels larger as well
};

struct BoxEdges {  // of a cell, or of a shape within one
    Place low, high;
};

class CardPainter : public Painter {
public:
    // `samples` is 1, 2, 4 or 8: how many points of each pixel are looked at along edges, which makes them smooth.
    CardPainter(Card& card, int width, int height, int samples = 4, Smooth smooth = Smooth::nothing);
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
    void draw_share(double share, Enlarge how = Enlarge::fsr1);  // `how` does not matter with Smooth::time
    void smooth_by(int samples, Smooth smooth);  // from the next picture on, as the constructor. Takes too long for every frame
    void forget_pictures();  // the next one has nothing to do with those before. A jump of the eye is noticed without this
    double share() const;
    int scene_width() const;  // how many pixels the scene is drawn with
    int scene_height() const;
    // What to draw besides, in all pictures from now on until told otherwise. It is copied.
    void put_on_top(const Flat& flat);
    void show_edges(const std::optional<BoxEdges>& edges);
    std::vector<std::uint8_t> rgb();     // of the last picture, three bytes a pixel from the top left. Waits for the card
    const CardNumbers& numbers() const;

private:
    friend class SdlWindow;  // puts the picture on the screen
    struct Parts;
    std::unique_ptr<Parts> parts_;
};

}  // namespace engine
