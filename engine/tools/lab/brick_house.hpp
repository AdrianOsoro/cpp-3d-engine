// A house of brick, or of brick with plaster over it, for scenes without cells: joints, stone round the windows, frames, sills, glass that mirrors, and a roof of tiles. All of it is made of
// upright and slanted beams, one shape for each material. Any number of them in one go, each with its own walls and its own door.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/rotation.hpp"
#include "engine/platform/screen.hpp"
#include "engine/view/bounced_light.hpp"
#include "engine/view/shape.hpp"

namespace lab {

// Its six sides, with the picture upright on the walls and in its true size. `turn` is about the point `about`; `moved`: another part of the picture, or
// neighbours look the same.
void beam(engine::Shape& to, engine::Vec3 low, engine::Vec3 high, engine::Quat turn = {}, engine::Vec3 about = {}, engine::Vec3 moved = {});

// The coverings of view/coverings.hpp as the painter keeps them, for houses and what stands beside them.
class Coverings {
public:
    enum Layer : std::uint32_t { tiles, bricks, planks, stones, roof_tiles, plain, cut_stone, level, plaster };
    explicit Coverings(engine::Painter& painter);
    ~Coverings();
    Coverings(const Coverings&) = delete;
    Coverings& operator=(const Coverings&) = delete;
    engine::Vec3 colour(Layer layer) const { return colours_[layer]; }  // how much light it throws back, on average
    engine::ShapeGroup group(engine::ShapeHandle shape, std::span<const engine::ShapeThing> things, Layer layer) const { return {.shape = shape, .things = things, .textures = textures_, .layer = layer, .reliefs = reliefs_}; }

private:
    engine::Painter& painter_;
    engine::TextureHandle textures_{}, reliefs_{};
    std::vector<engine::Vec3> colours_;
};

class BrickHouse {
public:
    // Its front is at z = 0 and looks to the south, its back at -kDeep, its middle at x = 0.
    static constexpr float kWide = 11, kHigh = 6.6F, kDeep = 7, kRidge = 2.6F;  // the ridge is so much higher than the walls
    struct One {
        engine::Transform at;
        engine::Vec3 walls{1, 1, 1}, door{0.02F, 0.09F, 0.07F};  // by how much the colour of the bricks or the plaster is changed; and the door's colour
        bool plastered = false;
        float lit = 0;  // how brightly lamps shine behind its windows
    };
    BrickHouse(engine::Painter& painter, const Coverings& coverings);
    ~BrickHouse();
    BrickHouse(const BrickHouse&) = delete;
    BrickHouse& operator=(const BrickHouse&) = delete;

    // Adds them to what goes to Painter::place_shapes(). `out` points into this until the next show().
    void show(std::span<const One> houses, engine::Place eye, std::vector<engine::ShapeGroup>& out, bool surrounds = false);
    // They stand still there, and throw light on what is round them.
    void throw_light(std::span<const One> houses, engine::BouncedLight& light) const;

private:
    enum Stuff : std::size_t { kBrick, kStone, kCut, kRoof, kPaint, kGlass, kDoor, kIron, kStuffs };
    struct Opening {
        float x0, x1, y0, y1;
        bool door;
    };
    using Shapes = std::array<engine::Shape, kStuffs>;
    static Shapes build();
    static engine::Surface surface_of(std::size_t stuff, const One& house);
    static void build_walls(Shapes& to);
    static void surround(Shapes& to, const Opening& o);
    static void build_window(Shapes& to, const Opening& o);
    static void build_door(Shapes& to, const Opening& o);
    static void build_roof(Shapes& to);
    static const std::array<Opening, 6> kOpenings;

    engine::Painter& painter_;
    const Coverings& coverings_;
    std::array<engine::ShapeHandle, kStuffs> kept_{};
    std::array<std::vector<engine::ShapeThing>, kStuffs> things_;  // of the walls only those of brick
    std::vector<engine::ShapeThing> plastered_;
};

}  // namespace lab
