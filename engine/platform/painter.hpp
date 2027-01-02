// Whoever draws, as the engine sees it: SoftwarePainter (engine/draw), which needs no graphics card, and CardPainter (engine/card).
// This header brings nothing of engine/voxel along, so that a game without cells can draw too. See screen.hpp.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <variant>
#include <vector>

#include "engine/base/no_room.hpp"
#include "engine/platform/draw_item.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/material.hpp"
#include "engine/view/mirror_box.hpp"
#include "engine/view/model.hpp"
#include "engine/view/packed_texture.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/texture.hpp"
#include "engine/view/water.hpp"

namespace engine {

struct Mesh;  // of cells, voxel/mesh.hpp: only who keeps one has to know it
struct Daylight;
struct Lamp;
struct Puff;
struct EyeRules;
struct LitCellsNews;
struct LightProbes;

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
    // The same for whoever has made their smaller ones beside the frames, so that no frame waits for that.
    // Throws std::invalid_argument if one has not even its largest.
    virtual void use_ready_patterns(const PatternLevels& all) {
        const auto largest = [](const auto& levels) {
            if (levels.empty()) {
                throw std::invalid_argument("a pattern without a picture");
            }
            return levels.front();
        };
        Patterns patterns;
        std::ranges::transform(all.images, std::back_inserter(patterns.images), largest);
        std::ranges::transform(all.reliefs, std::back_inserter(patterns.reliefs), largest);
        use_patterns(patterns);  // one that has no use for the smaller ones
    }
    virtual MeshHandle keep(const Mesh& mesh) = 0;  // throws NoRoom if there is no memory left for it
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
    // A picture or a relief as the converter has packed it, in place of a single one of those. Who takes none that are packed gets it unpacked.
    virtual TextureHandle keep_packed(const PackedTexture& packed) {
        const auto is = plain(packed);
        if (const Image* const colours = std::get_if<Image>(&is)) {
            return keep_textures({colours, 1});
        }
        if (const Relief* const relief = std::get_if<Relief>(&is)) {
            return keep_reliefs({relief, 1});
        }
        throw std::invalid_argument("a painter keeps pictures and reliefs, and no numbers for SurfaceMaps");
    }
    // Lamps that light what is near them, in all pictures from now on until told otherwise. The span stays the caller's, as with models.
    virtual void place_lamps(std::span<const Lamp>) {}
    // Whether varnish mirrors lamps, and whether they light the picture of the surroundings. They do, unless told otherwise. What the picture itself shows, lit windows
    // and things that glow, is mirrored as bright as it is in any case.
    virtual void mirror_lamps(bool) {}
    // Whether the edges of the sun's shadows grow wider with the distance to what throws them, as the sun's disc makes them. They do, unless told otherwise: then
    // all are as sharp as where things touch.
    virtual void soften_shadows(bool) {}
    // Smoke, fire and sparks, in the same way. The software painter leaves them out.
    virtual void place_puffs(std::span<const Puff>) {}
    // The light that spreads from cell to cell, from now on: without it the sky lights the inside of a house as if it had no roof. Only for
    // what is one metre to a cell. The painter keeps what it needs of the news.
    virtual void light_cells(const LitCellsNews&) {}
    // The light that surfaces throw on each other, from now on: BouncedLight::under() works it out for the light of a day, so it is told anew when that
    // changes. The painter keeps its own copy. Without it, or outside its box, all that is dull gets the light of the open sky. All that is lit takes it; cells do not throw it.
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

}  // namespace engine
