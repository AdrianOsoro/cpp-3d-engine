// A house as a game without blocks would have it: brick with joints, stone round the windows, frames, sills, glass that mirrors the sky, and a roof of
// tiles. All of it is made of upright and slanted beams, one shape for each material.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

#include "engine/tools/lab/scene.hpp"
#include "engine/view/coverings.hpp"

namespace lab {

using namespace engine;

namespace {

enum Stuff : std::size_t { kBrick, kStone, kCut, kWood, kRoof, kPaint, kGlass, kDoor, kPavement, kRoad, kIron, kStuffs };
enum Layer : std::uint32_t { kTiles, kBricks, kPlanks, kStones, kRoofTiles, kPlain, kCutStone, kSheet };

// Front and back at z = 0 and -kDeep, the middle at x = 0.
constexpr float kWide = 11, kHigh = 6.6F, kDeep = 7, kWall = 0.35F;
constexpr float kRidge = 2.6F, kEaves = 0.45F;  // how high the roof is, and how far it reaches over the walls
constexpr float kFrameDeep = 0.16F;             // glass lies so far behind the wall

struct Opening {
    float x0, x1, y0, y1;
    bool door;
};
constexpr std::array<Opening, 6> kOpenings{{{-4.5F, -3.1F, 1, 2.8F, false}, {-1.9F, -0.5F, 1, 2.8F, false}, {1.6F, 2.8F, 0.32F, 2.8F, true}, {-4.5F, -3.1F, 4.1F, 5.7F, false}, {-1.9F, -0.5F, 4.1F, 5.7F, false}, {1.5F, 2.9F, 4.1F, 5.7F, false}}};

// Its six sides, with the picture upright on the walls and in its true size. `turn` is about the point
// `about`; `moved`: another part of the picture, or neighbours look the same.
void beam(Shape& to, Vec3 low, Vec3 high, Quat turn = {}, Vec3 about = {}, Vec3 moved = {}) {
    const Vec3 middle = (low + high) * 0.5F, half = (high - low) * 0.5F;
    for (const Vec3 normal : {Vec3{0, 0, 1}, Vec3{1, 0, 0}, Vec3{0, 0, -1}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}}) {
        const Vec3 right = normal.y != 0 ? Vec3{1, 0, 0} : cross({0, 1, 0}, normal), down = cross(normal, right) * -1;
        const auto reach = [&](Vec3 way) { return std::abs(way.x) * half.x + std::abs(way.y) * half.y + std::abs(way.z) * half.z; };
        const auto first = static_cast<std::uint32_t>(to.corners.size());
        const Vec3 way = turned(turn, right);
        for (const auto& [u, v] : {std::pair{-1.0F, -1.0F}, {-1.0F, 1.0F}, {1.0F, 1.0F}, {1.0F, -1.0F}}) {
            const Vec3 at = middle + normal * reach(normal) + right * (u * reach(right)) + down * (v * reach(down));
            to.corners.push_back({.at = about + turned(turn, at - about), .normal = turned(turn, normal), .texture = {dot(at + moved, right) / kCoveringMetres, dot(at + moved, down) / kCoveringMetres}, .along = {way.x, way.y, way.z, -1}});
        }
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            to.triangles.push_back(first + corner);
        }
    }
}

class HouseWithoutCells final : public Scene {
public:
    explicit HouseWithoutCells(Host& host) : painter_(host.painter()) {
        const std::array<Covering, 8> looks{make_tiles(), make_bricks(), make_planks(), make_stones(), make_roof_tiles(), make_plain(), make_cut_stone(), make_level()};
        std::vector<Image> images;
        std::vector<Relief> reliefs;
        for (const Covering& look : looks) {
            images.push_back(look.image), reliefs.push_back(look.relief);
        }
        textures_ = painter_.keep_textures(images), reliefs_ = painter_.keep_reliefs(reliefs);
        build_walls();
        for (const Opening& o : kOpenings) {
            o.door ? build_door(o) : build_window(o);
        }
        build_roof();
        build_street();
        for (std::size_t i = 0; i < kStuffs; ++i) {
            kept_[i] = painter_.keep_shape(shapes_[i]);
            shapes_[i] = {};
        }
    }
    ~HouseWithoutCells() override {
        painter_.place_shapes({});
        for (const ShapeHandle shape : kept_) {
            painter_.forget_shape(shape);
        }
        painter_.forget_textures(textures_);
        painter_.forget_textures(reliefs_);
    }
    HouseWithoutCells(const HouseWithoutCells&) = delete;
    HouseWithoutCells& operator=(const HouseWithoutCells&) = delete;

    View view() const override { return {{-7.5, 1.9, 13}, {0.4, 4.1, 0}}; }
    void step() override { ++steps_; }
    void draw(Picture& picture, double) override {
        const Placement at = placement(Transform{}, picture.camera.eye);
        for (std::size_t i = 0; i < kStuffs; ++i) {
            things_[i] = {at, kSurfaces[i]};
            groups_[i] = {.shape = kept_[i], .things = {&things_[i], 1}, .only_shadow = false, .textures = textures_, .layer = kLayers[i], .who = {}, .reliefs = reliefs_};
        }
        painter_.place_shapes(groups_);
    }
    std::uint64_t state() const override { return mix(kNothingYet, steps_); }

private:
    static constexpr std::array<Surface, kStuffs> kSurfaces{{{.rough = 0.95F},                                             // brick
                                                             {.rough = 0.85F},                                             // stone in blocks
                                                             {.rough = 0.85F},                                             // and in one piece
                                                             {.red = 0.8F, .green = 0.7F, .blue = 0.6F, .rough = 0.7F},    // wood
                                                             {.rough = 0.7F},                                              // roof
                                                             {.red = 0.8F, .green = 0.79F, .blue = 0.75F, .rough = 0.4F},  // paint
                                                             {.red = 0.015F, .green = 0.02F, .blue = 0.025F, .rough = 0.04F},  // glass: dark behind, and it mirrors
                                                             {.red = 0.02F, .green = 0.09F, .blue = 0.07F, .rough = 0.25F},    // the door: lacquer
                                                             {.red = 0.75F, .green = 0.75F, .blue = 0.78F, .rough = 0.9F},     // pavement
                                                             {.red = 0.07F, .green = 0.07F, .blue = 0.075F, .rough = 0.95F},   // road
                                                             {.red = 0.09F, .green = 0.09F, .blue = 0.1F, .rough = 0.35F, .metal = 1}}};  // gutters
    static constexpr std::array<std::uint32_t, kStuffs> kLayers{kBricks, kStones, kCutStone, kPlanks, kRoofTiles, kPlain, kSheet, kPlain, kStones, kPlain, kPlain};

    // The front is cut into a grid by all edges of the openings, and what lies in none of them is wall.
    void build_walls() {
        std::vector<float> xs{-kWide / 2, kWide / 2}, ys{0.5F, kHigh};
        for (const Opening& o : kOpenings) {
            xs.insert(xs.end(), {o.x0, o.x1}), ys.insert(ys.end(), {o.y0, o.y1});
        }
        std::erase_if(ys, [](float y) { return y < 0.5F; });
        for (std::vector<float>* const all : {&xs, &ys}) {
            std::ranges::sort(*all);
            all->erase(std::ranges::unique(*all).begin(), all->end());
        }
        for (std::size_t j = 0; j + 1 < ys.size(); ++j) {
            for (std::size_t i = 0; i + 1 < xs.size(); ++i) {
                const float x = (xs[i] + xs[i + 1]) / 2, y = (ys[j] + ys[j + 1]) / 2;
                if (std::ranges::none_of(kOpenings, [&](const Opening& o) { return x > o.x0 && x < o.x1 && y > o.y0 && y < o.y1; })) {
                    beam(shapes_[kBrick], {xs[i], ys[j], -kWall}, {xs[i + 1], ys[j + 1], 0});
                }
            }
        }
        beam(shapes_[kBrick], {-kWide / 2, 0.5F, -kDeep}, {-kWide / 2 + kWall, kHigh, -kWall});
        beam(shapes_[kBrick], {kWide / 2 - kWall, 0.5F, -kDeep}, {kWide / 2, kHigh, -kWall});
        beam(shapes_[kBrick], {-kWide / 2 + kWall, 0.5F, -kDeep}, {kWide / 2 - kWall, kHigh, -kDeep + kWall});
        // The plinth stops at the door. A band between the storeys, and a cornice of three steps.
        for (const auto& [from, to] : {std::pair{-kWide / 2 - 0.08F, kOpenings[2].x0}, {kOpenings[2].x1, kWide / 2 + 0.08F}}) {
            beam(shapes_[kStone], {from, 0, -kDeep - 0.08F}, {to, 0.5F, 0.08F});
            beam(shapes_[kCut], {from, 0.5F, 0}, {to, 0.56F, 0.04F});
        }
        beam(shapes_[kCut], {-kWide / 2 - 0.05F, 3.35F, 0}, {kWide / 2 + 0.05F, 3.6F, 0.06F});
        beam(shapes_[kCut], {-kWide / 2 - 0.09F, 3.6F, 0}, {kWide / 2 + 0.09F, 3.67F, 0.11F});
        for (int i = 0; i < 3; ++i) {
            const float out = 0.07F * static_cast<float>(i + 1), low = kHigh - 0.59F + 0.14F * static_cast<float>(i);
            beam(shapes_[kCut], {-kWide / 2 - out, low, -kDeep - out}, {kWide / 2 + out, low + 0.14F, out});
        }
        for (const float side : {-1.0F, 1.0F}) {  // stones at the corners, long and short by turns
            for (int i = 0; i < 9; ++i) {
                const float long_one = i % 2 == 0 ? 0.55F : 0.32F, low = 0.62F + static_cast<float>(i) * 0.3F, edge = side * (kWide / 2 + 0.03F);
                beam(shapes_[kCut], {std::min(edge, edge - side * long_one), low, -(i % 2 == 0 ? 0.32F : 0.55F)}, {std::max(edge, edge - side * long_one), low + 0.285F, 0.03F});
                beam(shapes_[kCut], {std::min(edge, edge - side * long_one), low + 3.12F, -(i % 2 == 0 ? 0.32F : 0.55F)}, {std::max(edge, edge - side * long_one), low + 3.12F + 0.27F, 0.03F});
                if (i == 7) {
                    break;  // the cornice begins
                }
            }
        }
    }
    void surround(const Opening& o) {  // of stone, and a lintel with a keystone
        constexpr float kStrip = 0.16F, kOut = 0.05F;
        beam(shapes_[kCut], {o.x0 - kStrip, o.y0, 0}, {o.x0, o.y1, kOut});
        beam(shapes_[kCut], {o.x1, o.y0, 0}, {o.x1 + kStrip, o.y1, kOut});
        beam(shapes_[kCut], {o.x0 - kStrip - 0.06F, o.y1, 0}, {o.x1 + kStrip + 0.06F, o.y1 + 0.24F, kOut + 0.02F});
        const float middle = (o.x0 + o.x1) / 2;
        beam(shapes_[kCut], {middle - 0.12F, o.y1 - 0.03F, 0}, {middle + 0.12F, o.y1 + 0.3F, kOut + 0.06F});
    }
    void build_window(const Opening& o) {
        surround(o);
        beam(shapes_[kCut], {o.x0 - 0.22F, o.y0 - 0.12F, -kFrameDeep}, {o.x1 + 0.22F, o.y0, 0.14F});  // the sill
        constexpr float kBar = 0.07F, kThin = 0.03F, z = -kFrameDeep;
        beam(shapes_[kGlass], {o.x0, o.y0, z - 0.03F}, {o.x1, o.y1, z - 0.02F});
        Shape& paint = shapes_[kPaint];
        beam(paint, {o.x0, o.y0, z - 0.03F}, {o.x0 + kBar, o.y1, z + 0.05F}), beam(paint, {o.x1 - kBar, o.y0, z - 0.03F}, {o.x1, o.y1, z + 0.05F});
        beam(paint, {o.x0 + kBar, o.y0, z - 0.03F}, {o.x1 - kBar, o.y0 + kBar, z + 0.05F}), beam(paint, {o.x0 + kBar, o.y1 - kBar, z - 0.03F}, {o.x1 - kBar, o.y1, z + 0.05F});
        const float middle = (o.y0 + o.y1) / 2;  // two sashes, the lower one further in
        beam(paint, {o.x0 + kBar, middle - 0.035F, z - 0.03F}, {o.x1 - kBar, middle + 0.035F, z + 0.04F});
        for (int i = 1; i < 3; ++i) {
            const float x = std::lerp(o.x0, o.x1, static_cast<float>(i) / 3);
            beam(paint, {x - kThin / 2, o.y0 + kBar, z - 0.03F}, {x + kThin / 2, o.y1 - kBar, z + 0.01F});
        }
    }
    void build_door(const Opening& o) {
        surround(o);
        const float top = o.y1 - 0.45F, z = -0.2F;
        beam(shapes_[kGlass], {o.x0, top, z - 0.03F}, {o.x1, o.y1, z - 0.02F});  // a light above it
        beam(shapes_[kPaint], {o.x0, top, z - 0.03F}, {o.x1, top + 0.07F, z + 0.06F}), beam(shapes_[kPaint], {o.x0, o.y1 - 0.06F, z - 0.03F}, {o.x1, o.y1, z + 0.05F});
        Shape& door = shapes_[kDoor];
        beam(door, {o.x0, o.y0, z - 0.06F}, {o.x1, top, z - 0.02F});
        const float middle = (o.x0 + o.x1) / 2;
        for (const float y : {o.y0, o.y0 + 0.85F, top - 0.12F}) {
            beam(door, {o.x0 + 0.11F, y, z - 0.02F}, {o.x1 - 0.11F, y + 0.12F, z});
        }
        for (const float x : {o.x0, middle - 0.055F, o.x1 - 0.11F}) {
            beam(door, {x, o.y0, z - 0.02F}, {x + 0.11F, top, z});
        }
        beam(shapes_[kIron], {o.x1 - 0.09F, o.y0 + 0.98F, z}, {o.x1 - 0.03F, o.y0 + 1.04F, z + 0.07F});
        beam(shapes_[kCut], {o.x0 - 0.3F, 0, -0.1F}, {o.x1 + 0.3F, 0.32F, 0.45F}), beam(shapes_[kCut], {o.x0 - 0.3F, 0, 0.45F}, {o.x1 + 0.3F, 0.16F, 0.8F});
    }
    void build_roof() {
        const float half = kDeep / 2 + kEaves, slope = std::atan2(kRidge, kDeep / 2), length = half / std::cos(slope), foot = kHigh - kEaves * std::tan(slope);
        const float edge = kWide / 2 + 0.3F;
        // Each side lies flat, and is turned up about its lower edge.
        beam(shapes_[kRoof], {-edge, foot, kEaves - length}, {edge, foot + 0.09F, kEaves}, turn_about({1, 0, 0}, slope), {0, foot, kEaves});
        beam(shapes_[kRoof], {-edge, foot, -kDeep - kEaves}, {edge, foot + 0.09F, -kDeep - kEaves + length}, turn_about({1, 0, 0}, -slope), {0, foot, -kDeep - kEaves});
        beam(shapes_[kStone], {-edge, kHigh + kRidge + 0.02F, -kDeep / 2 - 0.11F}, {edge, kHigh + kRidge + 0.16F, -kDeep / 2 + 0.11F});
        for (int i = 0; i < 24; ++i) {  // the gables, in steps under the roof
            const float low = kHigh + kRidge * static_cast<float>(i) / 24, in = (kDeep / 2) * static_cast<float>(i + 1) / 24;
            for (const float x : {-kWide / 2, kWide / 2 - kWall}) {
                beam(shapes_[kBrick], {x, low, -kDeep + in}, {x + kWall, low + kRidge / 24, -in});
            }
        }
        beam(shapes_[kBrick], {3.2F, kHigh + 1, -3.1F}, {4.2F, kHigh + 3.7F, -2.3F}), beam(shapes_[kCut], {3.1F, kHigh + 3.7F, -3.2F}, {4.3F, kHigh + 3.85F, -2.2F});
        beam(shapes_[kIron], {-edge, foot - 0.06F, kEaves - 0.02F}, {edge, foot + 0.05F, kEaves + 0.11F});  // the gutter and its pipe
        beam(shapes_[kIron], {kWide / 2 - 0.85F, 0.1F, 0.04F}, {kWide / 2 - 0.76F, foot, 0.13F});
        beam(shapes_[kIron], {kWide / 2 - 0.85F, foot - 0.09F, 0.04F}, {kWide / 2 - 0.76F, foot, kEaves});
    }
    void build_street() {
        beam(shapes_[kPavement], {-30, -0.3F, -0.5F}, {30, 0, 3.4F}), beam(shapes_[kStone], {-30, -0.3F, 3.4F}, {30, 0.01F, 3.6F});
        beam(shapes_[kRoad], {-30, -0.4F, 3.6F}, {30, -0.13F, 16}), beam(shapes_[kRoad], {-30, -0.4F, -30}, {30, -0.02F, -0.5F});
        for (int i = 0; i < 16; ++i) {  // a fence of planks beside the house
            const float x = kWide / 2 + 0.4F + static_cast<float>(i) * 0.25F;
            beam(shapes_[kWood], {x, 0.005F, -0.4F}, {x + 1.7F, 0.245F, -0.35F}, turn_about({0, 0, 1}, std::numbers::pi_v<float> / 2), {x, 0, 0}, {static_cast<float>(i) * 0.7F, static_cast<float>(i) * 0.25F, 0});  // it lies along x until it is turned up
        }
        beam(shapes_[kWood], {kWide / 2 + 0.1F, 1.72F, -0.44F}, {kWide / 2 + 4.35F, 1.79F, -0.31F});
    }

    Painter& painter_;
    TextureHandle textures_{}, reliefs_{};
    std::array<Shape, kStuffs> shapes_;
    std::array<ShapeHandle, kStuffs> kept_{};
    std::array<ShapeThing, kStuffs> things_;
    std::array<ShapeGroup, kStuffs> groups_;
    int steps_ = 0;
};

const SceneEntry kEntry{"House without cells", "A house for a game without blocks. Go near the wall: joints, stones and the roof catch the light, though they are flat. The glass mirrors the sky.",
                        [](Host& host) { return std::make_unique<HouseWithoutCells>(host); }};

}  // namespace

}  // namespace lab
