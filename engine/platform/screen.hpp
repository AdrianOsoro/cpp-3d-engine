// The narrow line between the engine and the machine it runs on. Nothing else in the engine will know whether a window
// belongs to SDL or whether pictures are made by Vulkan, so either can be replaced, and tests need neither.
//   Painter: SoftwarePainter (engine/draw), which needs no graphics card, and CardPainter (engine/card).
//   Window: SdlWindow (engine/card).
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "engine/platform/actions.hpp"
#include "engine/platform/bindings.hpp"
#include "engine/platform/stick.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/model.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/texture.hpp"
#include "engine/view/water.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/mesh.hpp"

namespace engine {

struct Daylight;
struct Lamp;
struct Puff;
struct EyeRules;
struct LitCellsNews;
struct LightProbes;

enum class MeshHandle : std::uint32_t {};  // a mesh that the painter keeps in its own memory; never MeshHandle{}

struct DrawItem {
    MeshHandle mesh{};
    Place corner;             // of the section, in metres
    float cell = 1;           // width of a cell in metres: 1, 2, 4, 8 or 16
    std::uint8_t skirts = 0;  // a bit for each Side whose skirt is wanted
    // Whose picture this is, for what moves: any number but 0 that stays the same from picture to picture and that nothing else has with
    // the same mesh, such as number_of(Thing). 0 is the land, which stands still. A painter that smooths edges over time asks for it: it
    // remembers where the thing was when it was last drawn.
    std::uint64_t thing = 0;
};

enum class ModelHandle : std::uint32_t {};

// All things in view that have the same model: one call to the graphics card.
struct ModelGroup {
    ModelHandle model{};
    std::span<const Placement> placements;    // the first thing's parts, then the second's, and so on, counted from the eye
    std::span<const std::uint16_t> variants;  // one for each thing: which row of the model's palette it has
    bool only_shadow = false;                 // not in the picture, but near enough that its shadow may be
    // One for each thing, as DrawItem::thing; its edges are not smoothed if that is 0. Or none, if all of them stand as still as the land.
    std::span<const std::uint64_t> who{};
};

enum class ShapeHandle : std::uint32_t {};
enum class TextureHandle : std::uint32_t {};  // pictures of one size, each with a number from 0

// All things in view that have the same shape of triangles: one call to the graphics card.
struct ShapeGroup {
    ShapeHandle shape{};
    std::span<const ShapeThing> things;  // all of them clear, or none
    bool only_shadow = false;  // as in ModelGroup
    TextureHandle textures{};  // the colour of each thing is multiplied by a picture; none: plain
    std::uint32_t layer = 0;   // which of them
    std::span<const std::uint64_t> who{};  // as in ModelGroup
    TextureHandle reliefs{};   // from keep_reliefs(), the same layer; none: smooth
    // For a shape with a skin: how each bone has moved from where it was modelled, see skin() in animation/skeleton.hpp. All bones of the first thing, then
    // all of the next. None: it stands as it was modelled.
    std::span<const Placement> bones{};
    bool no_shadow = false;  // in the picture only. With a simpler shape at the same place that is only_shadow, fine detail costs nothing in the shadow maps
    bool surrounds = false;  // smooth things mirror it even where the picture does not show it, see Painter::mirror_around(). For what stands still: walls, ground
    // Not 0: all of it stands where it stood in the picture before, for as long as this number stays the same; so the card keeps its shadow instead of drawing
    // it for each picture. Another number whenever any of it moves, changes, comes or goes. Houses and trees; not what bends.
    std::uint64_t stays = 0;
};

// The free value of a Side. In a word that says how a surface looks it means: this belongs to a model, and faces anywhere.
inline constexpr std::uint32_t kModelSide = 7;

struct BoxEdges {  // of a cell, or of a shape within one
    Place low, high;
};

// Within the box smooth things mirror what is seen from `from`, which lies in the middle of it best, and as if all that stood at the box's walls.
struct MirrorBox {
    Place from, low, high;
};

// Thrown by keep() when the painter has no memory left for another mesh. All that it holds already stays good, so whoever
// draws the world can do with less detail.
struct NoRoom : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Painter {
public:
    virtual ~Painter() = default;
    virtual void use_materials(std::span<const Material> materials) = 0;
    // What the numbers in Material::water and WaterSurface::water mean, from now on. A painter that cannot draw water shows cells of it
    // in their plain colour, and surfaces not at all.
    virtual void use_waters(std::span<const Water>) {}
    // What the numbers in Material::pattern mean, from now on: pictures of one size, kPatternMetres wide, which make a colour lighter where
    // they are lighter than half the light (188 on the screen) and darker where they are darker. On average they should be that, or the
    // material looks another colour from near than from far. The same picture lies there once more, larger and soft, so that nobody sees it come
    // again; the fourth number says how much that counts: 255 for grains, little for bricks, which would look like stains. Their reliefs make the faces look uneven: their right is x, or z on what looks east or west,
    // and their down is y, or z on floors. A painter that cannot draw them shows the plain colour.
    virtual void use_patterns(const Patterns&) {}
    virtual MeshHandle keep(const Mesh& mesh) = 0;
    // From now on the handle shows nothing, whatever is kept later. To use it still is a mistake, which the log tells.
    virtual void forget(MeshHandle mesh) = 0;
    // Models of things that move. A painter that cannot draw them leaves them out.
    virtual ModelHandle keep_model(const BoxModel&) { return {}; }
    virtual void forget_model(ModelHandle) {}
    // What the next picture shows of them. It must stay where it is until that picture is drawn.
    virtual void place_models(std::span<const ModelGroup>) {}
    // The same for shapes of triangles. The software painter leaves them out.
    virtual ShapeHandle keep_shape(const Shape&) { return {}; }
    virtual void forget_shape(ShapeHandle) {}
    // From the next picture on its corners lie elsewhere, as those of a flag in the wind. As many as it was kept with, and the same triangles.
    virtual void change_shape(ShapeHandle, std::span<const ShapeCorner>) {}
    virtual void place_shapes(std::span<const ShapeGroup>) {}
    // Pictures for shapes, all of one size. They repeat beyond their edges. Throws std::invalid_argument if they do not fit together.
    virtual TextureHandle keep_textures(std::span<const Image>) { return {}; }
    virtual void forget_textures(TextureHandle) {}
    // The same for reliefs, see view/relief.hpp. They are given back with forget_textures() too.
    virtual TextureHandle keep_reliefs(std::span<const Relief>) { return {}; }
    // Lamps that light what is near them, in all pictures from now on until told otherwise. The span stays the caller's, as with models.
    virtual void place_lamps(std::span<const Lamp>) {}
    // Smoke, fire and sparks, in the same way. The software painter leaves them out.
    virtual void place_puffs(std::span<const Puff>) {}
    // The light that spreads from cell to cell, from now on: without it the sky lights the inside of a house as if it had no roof. Only for
    // what is one metre to a cell. The painter keeps what it needs of the news.
    virtual void light_cells(const LitCellsNews&) {}
    // The light that surfaces throw on each other, from now on: BouncedLight::under() works it out for the light of a day, so it is told anew when that
    // changes. The painter keeps its own copy. Without it, or outside its box, all that is dull gets the light of the open sky. Only shapes take it yet.
    virtual void throw_light(const LightProbes&) {}
    // From now on the picture gets darker before what is bright and brighter in the dark, as when an eye gets used to it. Nothing: it stays as it is.
    virtual void adapt_eye(const std::optional<EyeRules>&) {}
    virtual void let_pass(double) {}  // so many seconds, of the world, between the last picture and the next
    // What smooth things mirror of the shapes that surround them (ShapeGroup::surrounds) but are not in the picture: those behind the eye, say. Without it
    // they mirror the sky there. A room or a yard has one box; a game changes to that of the next as somebody goes there.
    virtual void mirror_around(const std::optional<MirrorBox>&) {}
    // The light of the day, from now on.
    virtual void use_daylight(const Daylight&) {}
    // One whole picture. Items come nearest first, so that a graphics card can skip what is hidden.
    virtual void draw(const Camera& camera, std::span<const DrawItem> items) = 0;
};

// How a picture drawn with fewer pixels is made as large as it should be: by mixing neighbours, or by AMD's FSR 1, which keeps
// edges sharp. A new way is added in card/enlarger.cpp.
enum class Enlarge : std::uint8_t { linear, fsr1 };

// Of the last picture. A painter without a graphics card leaves at 0 what it does not know.
struct PictureNumbers {
    int width = 0, height = 0, scene_width = 0, scene_height = 0;  // in pixels; the scene may be drawn with fewer
    std::size_t triangles = 0, sections = 0, commands = 0, calls = 0;
    std::size_t reserved_bytes = 0;  // on the card, for all meshes kept
    std::size_t shadow_maps = 0, shadow_bytes = 0;  // drawn anew for this picture; on the card for all of them
    double seconds_until_done = 0;   // from handing in a picture until the card was done with it
    bool sky_ready = true;           // false while its clouds are still being made or fade in
};

struct LookRules {
    float mouse = 0.0022F;  // radians for each step of the mouse
    float stick = 2.6F;     // radians a second with the stick pushed right over; arrow keys turn as fast
    bool mouse_turned = false;  // pushing the mouse away looks down
    StickRules stick_goes{};
    StickRules stick_turns{.curve = 1.6F};
};

class Window {
public:
    virtual ~Window() = default;
    // In true pixels, which on a sharp screen are smaller than the units its programs count in. Changes when the player
    // pulls at the window's edge.
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual bool visible() const = 0;  // false while it is minimised or fully covered: nothing needs to be drawn then
    // What the player did since the last call, `seconds` ago. While nothing is visible it waits a moment for something to
    // happen, so that a hidden game costs next to nothing.
    virtual Actions read_actions(double seconds) = 0;
    // From now on these keys do what they say; what is down is let go. Returns the inputs that this window does not know.
    virtual std::vector<std::string> use_bindings(const Bindings& bindings) = 0;
    // An input as the player reads it on the thing itself, on this keyboard.
    virtual std::string label_of(std::string_view input) const = 0;
    virtual void look_by(const LookRules& look) = 0;  // how far the head turns for the mouse and the stick
    // A held mouse is hidden, stays inside and turns the head. Without it the player can click elsewhere.
    virtual void hold_mouse(bool hold) = 0;
    virtual bool holds_mouse() const = 0;
    virtual void take_text(bool take) = 0;  // whether typed letters are wanted, see MenuInput::typed
    virtual void fill_screen(bool fill) = 0;
    virtual bool fills_screen() const = 0;
    // Pictures follow the screen's beat (vsync), as at the start, or each is shown at once: the quickest answer to a key, but it may
    // show parts of two pictures. False if this screen cannot do that; then all stays as it was.
    virtual bool follow_beat(bool follow) = 0;
    virtual double beat() const = 0;  // seconds from one picture of the screen to the next, 0 if unknown
    virtual void show() = 0;  // puts the last picture on the screen, and waits for its beat if it follows that
};

}  // namespace engine
