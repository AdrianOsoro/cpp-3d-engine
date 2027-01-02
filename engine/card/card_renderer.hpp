// The Renderer (render/renderer.hpp) that uses the graphics card: it draws snapshots, for games of any kind. Nothing of engine/voxel comes along, in this
// header or with the library engine_card_core; worlds made of cells are drawn by CardPainter, which shares all that is below with it.
//
//   CardRenderer renderer(*card);
//   renderer.smooth_over_time(true);
//   renderer.look(ViewId{}, {.shadows = ShadowQuality::normal, .occlusion = true, .mirrors = true, .glow = true});
//   const MeshId round = renderer.keep(ball(48));
//   snapshot.add({.at = {0, 1, 0}, .mesh = round});
//   renderer.draw(snapshot, std::array{View{.camera = camera, .width = 1920, .height = 1080}});
//
// HOW FEW CALLS. One call to the card shows all things with the same mesh, the same two pictures and the same needs (DrawNeeds), whatever else their materials
// say: colour, roughness and the like go along with each thing. What one sees through is drawn one by one, from far to near. Each TextureId is a picture of
// its own on the card, of its own size, and is bound before the calls that wear it. SDL has no way to let a call choose among all of them; and to lay those
// of one size into one stack would save only the binding, for a call still wears one.
//
// WHICH PICTURE COMES BEFORE. Smoothing over time asks where a thing was. That goes by InstanceId and part, so a thing may get another mesh, such as one with
// fewer triangles, and its motion goes on. One that bends is then moved a second time, with the bones it had: so its new mesh has to hang on the same bones.
// Only the corners that a mesh got by change() are not known of the mesh that it had before: for that one picture they count as lying still.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "engine/card/card.hpp"
#include "engine/card/card_numbers.hpp"
#include "engine/platform/painter.hpp"
#include "engine/render/renderer.hpp"
#include "engine/view/sun_view.hpp"

namespace engine {

struct CardView;

// What the pictures of a view have besides. Without a word they have none of it, as those of a CardPainter. Each is explained there.
struct CardLook {
    ShadowQuality shadows = ShadowQuality::off;
    bool occlusion = false, mirrors = false;  // only while edges are smoothed over time; the second only with the first
    bool glow = false;
    double share = 1;  // of the pixels each way, 0.5 to 1; then the picture is made larger
    Enlarge how = Enlarge::fsr1;
    float detail = 0.5F;  // what is far away is drawn with fewer triangles if it has them, and is off by no more pixels than these. 0: all is as it was made
    bool show_levels = false;  // to see how: what is as it was made is white, and each simpler level has a colour of its own, from green over yellow and red to violet
    friend bool operator==(const CardLook&, const CardLook&) = default;
};

class CardRenderer final : public Renderer {
public:
    explicit CardRenderer(Card& card, int samples = 4);  // as for a CardPainter
    ~CardRenderer() override;

    MeshId keep(const Shape& mesh) override;
    MeshId keep(const Shape& mesh, const ShapeLevels& levels) override;
    void change(MeshId mesh, std::span<const ShapeCorner> corners) override;  // not one that bends with bones: std::invalid_argument
    void forget(MeshId mesh) override;
    MaterialId keep(const SurfaceMaterial& material) override;
    void change(MaterialId material, const SurfaceMaterial& to) override;
    void forget(MaterialId material) override;
    TextureId keep(const Image& colours) override;
    TextureId keep(const Relief& relief) override;
    TextureId keep(const NumberImage& numbers) override;
    TextureId keep(const PackedTexture& packed) override;
    void change(TextureId texture, const Image& to) override;
    void change(TextureId texture, const Relief& to) override;
    void change(TextureId texture, const NumberImage& to) override;
    void change(TextureId texture, const PackedTexture& to) override;
    void forget(TextureId texture) override;
    void use_waters(std::span<const Water> waters) override;
    void use_patterns(const Patterns& patterns) override;

    // Does not wait for the card. All views share the daylight, the clouds, the probes and what is seen all around from the mirror box; that last is taken
    // with the shadows and for the eye of the first view. What moves on by itself, such as clouds that fade in, does so once for each call.
    // As long as `day` and `probes` of the snapshot are the same pointers, nothing is done for them; another `day` is worth some milliseconds, and with clouds
    // more than half a second.
    void draw(const Snapshot& snapshot, std::span<const View> views) override;
    void forget_view(ViewId view) override;  // its look stays

    void look(ViewId view, const CardLook& look);  // from its next picture on, also of one that was never drawn. std::invalid_argument for a wrong share
    void smooth_over_time(bool wanted);            // for all views, see CardPainter
    void mirror_lamps(bool wanted);                // for all views, see Painter
    void soften_shadows(bool wanted);              // the same
    void take_packed(bool wanted);                 // see Textures: for whoever wants to compare
    void draw_clouds(bool wanted, Clouds when = Clouds::at_once);
    bool sky_ready() const;

    // Of the last picture of a view. std::invalid_argument if it has none.
    std::vector<std::uint8_t> rgb(ViewId view) const;  // three bytes a pixel from the top left. Waits for the card
    const CardNumbers& numbers(ViewId view) const;

private:
    friend class ViewWindow;  // puts a picture on the screen
    const CardView& drawn(ViewId view) const;
    struct Inside;
    std::unique_ptr<Inside> inside_;
};

}  // namespace engine
