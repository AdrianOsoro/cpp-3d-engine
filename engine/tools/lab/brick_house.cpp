#include "engine/tools/lab/brick_house.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "engine/view/coverings.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kWall = 0.35F;       // thick
constexpr float kEaves = 0.45F;      // how far the roof reaches over the walls
constexpr float kFrameDeep = 0.16F;  // glass lies so far behind the wall
constexpr std::array<Surface, 8> kSurfaces{{{.rough = 0.95F},                                                  // brick
                                            {.rough = 0.85F},                                                  // stone in blocks
                                            {.rough = 0.85F},                                                  // and in one piece
                                            {.rough = 0.7F},                                                   // roof
                                            {.red = 0.8F, .green = 0.79F, .blue = 0.75F, .rough = 0.4F},       // paint
                                            {.red = 0.015F, .green = 0.02F, .blue = 0.025F, .rough = 0.04F},   // glass: dark behind, and it mirrors
                                            {.rough = 0.25F},                                                  // the door: lacquer
                                            {.red = 0.09F, .green = 0.09F, .blue = 0.1F, .rough = 0.35F, .metal = 1}}};  // gutters
constexpr std::array<Coverings::Layer, 8> kLayers{Coverings::bricks, Coverings::stones, Coverings::cut_stone, Coverings::roof_tiles, Coverings::plain, Coverings::level, Coverings::plain, Coverings::plain};

}  // namespace

void beam(Shape& to, Vec3 low, Vec3 high, Quat turn, Vec3 about, Vec3 moved) {
    const Vec3 middle = (low + high) * 0.5F, half{std::abs(high.x - low.x) / 2, std::abs(high.y - low.y) / 2, std::abs(high.z - low.z) / 2};  // whoever turns its corners may have swapped them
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

Coverings::Coverings(Painter& painter) : painter_(painter) {
    std::vector<Image> images;
    std::vector<Relief> reliefs;
    for (const Covering& look : {make_tiles(), make_bricks(), make_planks(), make_stones(), make_roof_tiles(), make_plain(), make_cut_stone(), make_level(), make_plaster()}) {  // as Layer says
        const std::array<float, 3> mean = mean_light(look.image);
        images.push_back(look.image), reliefs.push_back(look.relief), colours_.push_back({mean[0], mean[1], mean[2]});
    }
    textures_ = painter_.keep_textures(images), reliefs_ = painter_.keep_reliefs(reliefs);
}
Coverings::~Coverings() {
    painter_.forget_textures(textures_);
    painter_.forget_textures(reliefs_);
}

const std::array<BrickHouse::Opening, 6> BrickHouse::kOpenings{{{-4.5F, -3.1F, 1, 2.8F, false}, {-1.9F, -0.5F, 1, 2.8F, false}, {1.6F, 2.8F, 0.32F, 2.8F, true}, {-4.5F, -3.1F, 4.1F, 5.7F, false}, {-1.9F, -0.5F, 4.1F, 5.7F, false}, {1.5F, 2.9F, 4.1F, 5.7F, false}}};

BrickHouse::BrickHouse(Painter& painter, const Coverings& coverings) : painter_(painter), coverings_(coverings) {
    std::ranges::transform(build(), kept_.begin(), [&](const Shape& shape) { return painter_.keep_shape(shape); });
}
BrickHouse::Shapes BrickHouse::build() {
    Shapes shapes;
    build_walls(shapes);
    for (const Opening& o : kOpenings) {
        o.door ? build_door(shapes, o) : build_window(shapes, o);
    }
    build_roof(shapes);
    return shapes;
}

Surface BrickHouse::surface_of(std::size_t stuff, const One& house) {
    Surface surface = kSurfaces[stuff];
    if (stuff == kBrick || stuff == kDoor) {
        const Vec3 colour = stuff == kBrick ? house.walls : house.door;
        surface.red = colour.x, surface.green = colour.y, surface.blue = colour.z;
    }
    if (stuff == kGlass) {
        surface.shines = {house.lit, house.lit * 0.55F, house.lit * 0.22F};
    }
    return surface;
}

void BrickHouse::throw_light(std::span<const One> houses, BouncedLight& light) const {
    const Shapes shapes = build();
    for (const One& house : houses) {
        for (std::size_t i = 0; i < kStuffs; ++i) {
            const Surface surface = surface_of(i, house);
            const Vec3 picture = coverings_.colour(i == kBrick && house.plastered ? Coverings::plaster : kLayers[i]);
            light.add(shapes[i], house.at, {surface.red * picture.x, surface.green * picture.y, surface.blue * picture.z}, {surface.shines[0], surface.shines[1], surface.shines[2]});
        }
    }
}

BrickHouse::~BrickHouse() {
    for (const ShapeHandle shape : kept_) {
        painter_.forget_shape(shape);
    }
}

void BrickHouse::show(std::span<const One> houses, Place eye, std::vector<ShapeGroup>& out, bool surrounds) {
    const auto add = [&](std::size_t stuff, std::span<const ShapeThing> things, Coverings::Layer layer) {
        if (!things.empty()) {
            out.push_back(coverings_.group(kept_[stuff], things, layer));
            out.back().surrounds = surrounds;
        }
    };
    plastered_.clear();
    for (std::size_t i = 0; i < kStuffs; ++i) {
        things_[i].clear();
        for (const One& house : houses) {
            (i == kBrick && house.plastered ? plastered_ : things_[i]).push_back({placement(house.at, eye), surface_of(i, house)});
        }
        add(i, things_[i], kLayers[i]);
    }
    add(kBrick, plastered_, Coverings::plaster);
}

// The front is cut into a grid by all edges of the openings, and what lies in none of them is wall.
void BrickHouse::build_walls(Shapes& to) {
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
                beam(to[kBrick], {xs[i], ys[j], -kWall}, {xs[i + 1], ys[j + 1], 0});
            }
        }
    }
    beam(to[kBrick], {-kWide / 2, 0.5F, -kDeep}, {-kWide / 2 + kWall, kHigh, -kWall});
    beam(to[kBrick], {kWide / 2 - kWall, 0.5F, -kDeep}, {kWide / 2, kHigh, -kWall});
    beam(to[kBrick], {-kWide / 2 + kWall, 0.5F, -kDeep}, {kWide / 2 - kWall, kHigh, -kDeep + kWall});
    // The plinth stops at the door. A band between the storeys, and a cornice of three steps.
    for (const auto& [left, right] : {std::pair{-kWide / 2 - 0.08F, kOpenings[2].x0}, {kOpenings[2].x1, kWide / 2 + 0.08F}}) {
        beam(to[kStone], {left, 0, -kDeep - 0.08F}, {right, 0.5F, 0.08F});
        beam(to[kCut], {left, 0.5F, 0}, {right, 0.56F, 0.04F});
    }
    beam(to[kCut], {-kWide / 2 - 0.05F, 3.35F, 0}, {kWide / 2 + 0.05F, 3.6F, 0.06F});
    beam(to[kCut], {-kWide / 2 - 0.09F, 3.6F, 0}, {kWide / 2 + 0.09F, 3.67F, 0.11F});
    for (int i = 0; i < 3; ++i) {
        const float out = 0.07F * static_cast<float>(i + 1), low = kHigh - 0.59F + 0.14F * static_cast<float>(i);
        beam(to[kCut], {-kWide / 2 - out, low, -kDeep - out}, {kWide / 2 + out, low + 0.14F, out});
    }
    for (const float side : {-1.0F, 1.0F}) {  // stones at the corners, long and short by turns
        for (int i = 0; i < 9; ++i) {
            const float long_one = i % 2 == 0 ? 0.55F : 0.32F, low = 0.62F + static_cast<float>(i) * 0.3F, edge = side * (kWide / 2 + 0.03F);
            beam(to[kCut], {std::min(edge, edge - side * long_one), low, -(i % 2 == 0 ? 0.32F : 0.55F)}, {std::max(edge, edge - side * long_one), low + 0.285F, 0.03F});
            beam(to[kCut], {std::min(edge, edge - side * long_one), low + 3.12F, -(i % 2 == 0 ? 0.32F : 0.55F)}, {std::max(edge, edge - side * long_one), low + 3.12F + 0.27F, 0.03F});
            if (i == 7) {
                break;  // the cornice begins
            }
        }
    }
}

void BrickHouse::surround(Shapes& to, const Opening& o) {  // of stone, and a lintel with a keystone
    constexpr float kStrip = 0.16F, kOut = 0.05F;
    beam(to[kCut], {o.x0 - kStrip, o.y0, 0}, {o.x0, o.y1, kOut});
    beam(to[kCut], {o.x1, o.y0, 0}, {o.x1 + kStrip, o.y1, kOut});
    beam(to[kCut], {o.x0 - kStrip - 0.06F, o.y1, 0}, {o.x1 + kStrip + 0.06F, o.y1 + 0.24F, kOut + 0.02F});
    const float middle = (o.x0 + o.x1) / 2;
    beam(to[kCut], {middle - 0.12F, o.y1 - 0.03F, 0}, {middle + 0.12F, o.y1 + 0.3F, kOut + 0.06F});
}

void BrickHouse::build_window(Shapes& to, const Opening& o) {
    surround(to, o);
    beam(to[kCut], {o.x0 - 0.22F, o.y0 - 0.12F, -kFrameDeep}, {o.x1 + 0.22F, o.y0, 0.14F});  // the sill
    constexpr float kBar = 0.07F, kThin = 0.03F, z = -kFrameDeep;
    beam(to[kGlass], {o.x0, o.y0, z - 0.03F}, {o.x1, o.y1, z - 0.02F});
    Shape& paint = to[kPaint];
    beam(paint, {o.x0, o.y0, z - 0.03F}, {o.x0 + kBar, o.y1, z + 0.05F}), beam(paint, {o.x1 - kBar, o.y0, z - 0.03F}, {o.x1, o.y1, z + 0.05F});
    beam(paint, {o.x0 + kBar, o.y0, z - 0.03F}, {o.x1 - kBar, o.y0 + kBar, z + 0.05F}), beam(paint, {o.x0 + kBar, o.y1 - kBar, z - 0.03F}, {o.x1 - kBar, o.y1, z + 0.05F});
    const float middle = (o.y0 + o.y1) / 2;  // two sashes, the lower one further in
    beam(paint, {o.x0 + kBar, middle - 0.035F, z - 0.03F}, {o.x1 - kBar, middle + 0.035F, z + 0.04F});
    for (int i = 1; i < 3; ++i) {
        const float x = std::lerp(o.x0, o.x1, static_cast<float>(i) / 3);
        beam(paint, {x - kThin / 2, o.y0 + kBar, z - 0.03F}, {x + kThin / 2, o.y1 - kBar, z + 0.01F});
    }
}

void BrickHouse::build_door(Shapes& to, const Opening& o) {
    surround(to, o);
    const float top = o.y1 - 0.45F, z = -0.2F;
    beam(to[kGlass], {o.x0, top, z - 0.03F}, {o.x1, o.y1, z - 0.02F});  // a light above it
    beam(to[kPaint], {o.x0, top, z - 0.03F}, {o.x1, top + 0.07F, z + 0.06F}), beam(to[kPaint], {o.x0, o.y1 - 0.06F, z - 0.03F}, {o.x1, o.y1, z + 0.05F});
    Shape& door = to[kDoor];
    beam(door, {o.x0, o.y0, z - 0.06F}, {o.x1, top, z - 0.02F});
    const float middle = (o.x0 + o.x1) / 2;
    for (const float y : {o.y0, o.y0 + 0.85F, top - 0.12F}) {
        beam(door, {o.x0 + 0.11F, y, z - 0.02F}, {o.x1 - 0.11F, y + 0.12F, z});
    }
    for (const float x : {o.x0, middle - 0.055F, o.x1 - 0.11F}) {
        beam(door, {x, o.y0, z - 0.02F}, {x + 0.11F, top, z});
    }
    beam(to[kIron], {o.x1 - 0.09F, o.y0 + 0.98F, z}, {o.x1 - 0.03F, o.y0 + 1.04F, z + 0.07F});
    beam(to[kCut], {o.x0 - 0.3F, 0, -0.1F}, {o.x1 + 0.3F, 0.32F, 0.45F}), beam(to[kCut], {o.x0 - 0.3F, 0, 0.45F}, {o.x1 + 0.3F, 0.16F, 0.8F});
}

void BrickHouse::build_roof(Shapes& to) {
    const float half = kDeep / 2 + kEaves, slope = std::atan2(kRidge, kDeep / 2), length = half / std::cos(slope), foot = kHigh - kEaves * std::tan(slope);
    const float edge = kWide / 2 + 0.3F;
    // Each side lies flat, and is turned up about its lower edge.
    beam(to[kRoof], {-edge, foot, kEaves - length}, {edge, foot + 0.09F, kEaves}, turn_about({1, 0, 0}, slope), {0, foot, kEaves});
    beam(to[kRoof], {-edge, foot, -kDeep - kEaves}, {edge, foot + 0.09F, -kDeep - kEaves + length}, turn_about({1, 0, 0}, -slope), {0, foot, -kDeep - kEaves});
    beam(to[kStone], {-edge, kHigh + kRidge + 0.02F, -kDeep / 2 - 0.11F}, {edge, kHigh + kRidge + 0.16F, -kDeep / 2 + 0.11F});
    for (int i = 0; i < 24; ++i) {  // the gables, in steps under the roof
        const float low = kHigh + kRidge * static_cast<float>(i) / 24, in = (kDeep / 2) * static_cast<float>(i + 1) / 24;
        for (const float x : {-kWide / 2, kWide / 2 - kWall}) {
            beam(to[kBrick], {x, low, -kDeep + in}, {x + kWall, low + kRidge / 24, -in});
        }
    }
    beam(to[kBrick], {3.2F, kHigh + 1, -3.1F}, {4.2F, kHigh + 3.7F, -2.3F}), beam(to[kCut], {3.1F, kHigh + 3.7F, -3.2F}, {4.3F, kHigh + 3.85F, -2.2F});
    beam(to[kIron], {-edge, foot - 0.06F, kEaves - 0.02F}, {edge, foot + 0.05F, kEaves + 0.11F});  // the gutter and its pipe
    beam(to[kIron], {kWide / 2 - 0.85F, 0.1F, 0.04F}, {kWide / 2 - 0.76F, foot, 0.13F});
    beam(to[kIron], {kWide / 2 - 0.85F, foot - 0.09F, 0.04F}, {kWide / 2 - 0.76F, foot, kEaves});
}

}  // namespace lab
