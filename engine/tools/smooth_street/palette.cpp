#include "engine/tools/smooth_street/palette.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <utility>

namespace street {

namespace {

constexpr int kSquares = 16, kEdge = 4;  // so many side by side, and so many points each
static_assert(kStuffs <= std::size_t{kSquares} * kSquares);

template <typename Made>
void fill_square(std::vector<std::uint8_t>& rgba, std::size_t stuff, const Made& points) {
    const auto across = static_cast<int>(stuff) % kSquares * kEdge, down = static_cast<int>(stuff) / kSquares * kEdge;
    for (int y = down; y < down + kEdge; ++y) {
        for (int x = across; x < across + kEdge; ++x) {
            std::ranges::copy(points, rgba.begin() + static_cast<std::ptrdiff_t>((y * kSquares * kEdge + x) * 4));
        }
    }
}
std::uint8_t byte_of(float share) { return static_cast<std::uint8_t>(std::lround(std::clamp(share, 0.0F, 1.0F) * 255)); }

}  // namespace

bool is_plain(Stuff stuff) {
    const StuffLook& look = look_of(stuff);
    return stuff != Stuff::palette && look.cover == Cover::plain && look.clear == 0 && look.holes == 0 && !look.veil;
}

Solid with_palette(Solid solid) {
    Solid all;
    for (std::size_t i = 0; i < kStuffs; ++i) {
        if (!is_plain(static_cast<Stuff>(i))) {
            continue;
        }
        engine::Shape& from = solid.shapes[i];
        const auto middle = [](std::size_t number) { return (static_cast<float>(number) + 0.5F) / static_cast<float>(kSquares); };
        engine::Shape& to = all.of(Stuff::palette);
        const auto before = static_cast<std::uint32_t>(to.corners.size());
        for (engine::ShapeCorner corner : from.corners) {
            corner.texture = {middle(i % kSquares), middle(i / kSquares)};
            to.corners.push_back(corner);
        }
        std::ranges::transform(from.triangles, std::back_inserter(to.triangles), [&](std::uint32_t at) { return at + before; });
        from = {};
    }
    solid.add(all);
    return solid;
}

PalettePictures palette_for(const Weather& weather) {
    constexpr int kWide = kSquares * kEdge;
    const std::vector<std::uint8_t> none(static_cast<std::size_t>(kWide * kWide) * 4, 255);
    PalettePictures out{.colours = {kWide, kWide, none}, .glow = {kWide, kWide, none}, .rough_metal = {.width = kWide, .height = kWide, .rgba = none}};
    std::array<engine::Surface, kStuffs> surfaces;
    for (std::size_t i = 0; i < kStuffs; ++i) {
        surfaces[i] = surface_of(static_cast<Stuff>(i), weather);
        out.glows = is_plain(static_cast<Stuff>(i)) ? std::max(out.glows, std::ranges::max(surfaces[i].shines)) : out.glows;
    }
    for (std::size_t i = 0; i < kStuffs; ++i) {
        const engine::Surface& one = surfaces[i];
        const auto shine = [&](std::size_t k) { return engine::screen_of(out.glows > 0 ? std::min(one.shines[k] / out.glows, 1.0F) : 0); };
        constexpr std::uint8_t kFull = 255;
        fill_square(out.colours.rgba, i, std::array{engine::screen_of(one.red), engine::screen_of(one.green), engine::screen_of(one.blue), kFull});
        fill_square(out.rough_metal.rgba, i, std::array{kFull, byte_of(one.rough), byte_of(one.metal), kFull});
        fill_square(out.glow.rgba, i, std::array{shine(0), shine(1), shine(2), kFull});
    }
    return out;
}

}  // namespace street
