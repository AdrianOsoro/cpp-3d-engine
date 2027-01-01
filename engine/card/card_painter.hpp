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
#include "engine/draw/debug_lines.hpp"
#include "engine/draw/flat.hpp"
#include "engine/platform/screen.hpp"
#include "engine/render/ids.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/sun_view.hpp"
#include "engine/view/water.hpp"

namespace engine {

class Overlay;

struct CardNumbers {
    std::size_t triangles = 0, sections = 0, commands = 0, calls = 0;  // of the last picture
    std::size_t things_seen_before = 0, things_begun_anew = 0;         // of the last picture's, while edges are smoothed over time
    std::size_t things_stiff = 0;                                      // of the last picture's: they were given bones and stand as they were modelled. The log says why
    std::size_t mesh_bytes = 0, reserved_bytes = 0;                    // on the card, for all meshes kept
    std::size_t depth_triangles = 0;                                   // drawn before those, for their depth alone
    std::size_t shadow_maps = 0, shadow_triangles = 0;                 // drawn anew for the last picture
    std::size_t moving_shadow_maps = 0;                                // the same, for what moves
    std::size_t lamp_shadow_maps = 0;                                  // the same, for lamps: sheets with six fields each
    std::size_t shadow_bytes = 0;                                      // on the card, for all maps of this view
};

// A camera of its own (ViewId), with its own size, eye, shadows and everything that one picture leaves for the next. The game chooses the numbers;
// kFirstView is there from the start.
inline constexpr ViewId kFirstView{};

enum class Clouds : std::uint8_t { at_once, little_by_little };

class CardPainter : public Painter {
public:
    // `samples` is 1, 2, 4 or 8: how many points of each pixel are looked at along edges, which makes them smooth.
    // `to_sun`: from where the light comes, for good.
    CardPainter(Card& card, int width, int height, int samples = 4, Vec3 to_sun = kAfternoonSun);
    CardPainter(Card& card, int width, int height, int samples, const Daylight& day);  // any light, also one without a sun
    ~CardPainter() override;

    // SEVERAL VIEWS, for a mirror in a car, a map or a second player. A game with one camera needs none of this.
    //
    // All calls mean the view in use, and a new one begins as a new painter does: nothing is placed in it, and it has no shadows, glow, soft shade or mirrors
    // until it is told. So a game says for each view what it says for one, and draws it. All views have in common what is kept (meshes, models, shapes,
    // textures) and what these set: use_materials(), use_waters(), use_patterns(), use_daylight(), draw_clouds(), light_cells(), throw_light(),
    // mirror_around(), draw_film(), calm_curves() and smooth_over_time(), with the samples. The window shows the first view, and lay_over() lies over that.
    //
    // What moves on by itself does so once for each frame: clouds that fade in, and the surroundings, which are taken with what is placed in the view that
    // comes first. A frame ends when a view is drawn for the second time. change_shape() is called once for all.
    void begin_view(ViewId view, int width, int height);  // it is not in use yet. If the card refuses, there is none
    void use_view(ViewId view);
    ViewId view() const;
    void forget_view(ViewId view);  // gives back all it has on the card. Not the first. If it was in use, the first is now
    // These throw std::invalid_argument for a view that has not begun, or has already.

    void use_materials(std::span<const Material> materials) override;
    // The mesh is copied at once to where the card can fetch it, and is there for the next picture. Whoever loads a world
    // decides how much to hand over in one frame.
    MeshHandle keep(const Mesh& mesh) override;
    void forget(MeshHandle mesh) override;
    ModelHandle keep_model(const BoxModel& model) override;
    void forget_model(ModelHandle model) override;
    void place_models(std::span<const ModelGroup> groups) override;
    ShapeHandle keep_shape(const Shape& shape) override;
    void forget_shape(ShapeHandle shape) override;
    void change_shape(ShapeHandle shape, std::span<const ShapeCorner> corners) override;
    TextureHandle keep_textures(std::span<const Image> layers) override;
    void forget_textures(TextureHandle textures) override;
    TextureHandle keep_reliefs(std::span<const Relief> layers) override;
    void place_shapes(std::span<const ShapeGroup> groups) override;
    void place_lamps(std::span<const Lamp> lamps) override;
    void place_puffs(std::span<const Puff> puffs) override;
    void light_cells(const LitCellsNews& news) override;
    void throw_light(const LightProbes& light) override;
    void adapt_eye(const std::optional<EyeRules>& eye) override;
    void let_pass(double seconds) override;
    void mirror_around(const std::optional<MirrorBox>& box) override;
    void use_daylight(const Daylight& day) override;  // sky and shadows follow; the clouds keep their shape
    void lay_over(Overlay* overlay) const;  // in all pictures of the first view from now on, until told nullptr
    void draw(const Camera& camera, std::span<const DrawItem> items) override;  // does not wait for the card

    void resize(int width, int height);
    int width() const;
    int height() const;
    // Draws the scene with this share of the pixels each way, 0.5 to 1, and makes it larger afterwards. What lies on
    // top is always drawn at full size. At 1 nothing is enlarged and `how` does not matter.
    void draw_share(double share, Enlarge how = Enlarge::fsr1);
    double share() const;
    // Clouds in the sky, from now on. To work them out takes the card about 0.6 seconds (a Radeon 780M). Little by little means one
    // piece of about 4 ms before each picture but the first; until all are done the sky has none, and then they fade in. If the
    // card refuses, everything stays as it was.
    void draw_clouds(bool wanted, Clouds when = Clouds::at_once);
    bool sky_ready() const;  // nothing of it is still to come
    // How light becomes the colours of a screen: as film does it (view/tone.hpp), as from the start, or just as it is, cut off at white. The second is for
    // comparing, and for whoever wants to measure light in a picture.
    void draw_film(bool wanted);
    // Where a shape bends so tightly that a pixel sees it from many sides at once, as the edge of a car from afar, it mirrors softly instead of
    // sparkling. As from the start; without it is for comparing.
    void calm_curves(bool wanted);
    // A faint glow round very bright places, from now on.
    void draw_glow(bool wanted);
    // Moves all that belongs to the scene by a part of a pixel, in all pictures from now on, for whoever mixes several into one. What
    // lies on top stays.
    void shift_scene(float right, float down);
    // Edges are smoothed over time from now on: one sample for each pixel instead of what the constructor was told, another one in each
    // picture, and mixed with what the pictures before have shown there. So a picture depends on those before it, and on their number.
    // While nothing changes the picture settles in about a second, and then stands still. If the card refuses, all stays as it was.
    void smooth_over_time(bool wanted);
    bool smooths_over_time() const;
    int samples() const;  // of each pixel, as they are now: fewer than the constructor was told if the card cannot do as many
    // Soft shade where things stand close together, 2.5 m around. It is worked out from the depths of the picture, which can be read only while
    // edges are smoothed over time: otherwise this does nothing.
    void draw_occlusion(bool wanted);
    // Smooth things and water mirror what stands around them, as far as the picture before shows it, and else the sky as without this. Only together
    // with draw_occlusion(), whose depths it reads.
    void draw_mirrors(bool wanted);
    // The next picture has nothing to do with the last ones. For another size, and an eye that is suddenly far away, this happens by itself.
    void forget_pictures();
    int scene_width() const;  // how many pixels the scene is drawn with
    int scene_height() const;
    // What to draw besides, in all pictures from now on until told otherwise. It is copied.
    void put_on_top(const Flat& flat);
    // Shadows of the sun, from now on. They follow the painter's own sun, and take away only its part of the light. Without this call
    // there are none, and nothing is kept for them. If the card refuses, everything stays as it was.
    void draw_shadows(ShadowQuality quality);
    ShadowQuality shadows() const;
    // What may throw a shadow in the next pictures: everything round the eye that has a mesh, seen or not, in the same detail
    // in which it is drawn. `coarser` is the same, but what lies wholly within coarse_casters_within() metres of the eye may
    // be coarser: it serves only for shadows on land further away, and saves the card most of the work.
    void throw_shadows(std::span<const DrawItem> casters, std::span<const DrawItem> coarser);
    double coarse_casters_within() const;
    // What moves and may throw a shadow in the next pictures, seen or not. Say it anew for each. It throws shadows up to about 80 m away.
    void throw_moving_shadows(std::span<const DrawItem> casters);
    // What the materials call water, and surfaces of it, look like water from now on. Without this call nothing is kept for it. If the
    // card refuses, everything stays as it was.
    void use_waters(std::span<const Water> waters) override;
    void use_patterns(const Patterns& patterns) override;
    // Water that is no cells, and how long the waves have run. Both stay until told otherwise.
    void lay_waters(std::span<const WaterSurface> surfaces, double seconds);
    void show_edges(const std::optional<BoxEdges>& edges);
    // Lines through walls lie over everything but glass. Without any lines this costs nothing.
    void show_lines(const DebugLines& lines);
    std::vector<std::uint8_t> rgb();     // of the last picture, three bytes a pixel from the top left. Waits for the card
    const CardNumbers& numbers() const;
    // From handing in a picture until the card was done with it, for the last one that is done. Waiting for the picture before is
    // in it (see card_watch.hpp).
    double seconds_until_done() const;

private:
    friend class SdlWindow;  // puts the picture on the screen
    friend class Puffs;
    friend class Shadows;
    friend class WatersInView;
    struct Parts;      // painter_parts.hpp: what all views have in common
    struct ViewState;  // view_state.hpp: what belongs to one of them
    std::unique_ptr<Parts> parts_;
};

}  // namespace engine
