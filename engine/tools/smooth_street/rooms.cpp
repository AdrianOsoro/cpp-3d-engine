#include "engine/tools/smooth_street/rooms.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "engine/view/noise.hpp"

namespace street {

using engine::chance;

namespace {

using Colour = std::array<float, 3>;
constexpr int kEdge = 1024;
constexpr float kPi = 3.14159265F;

struct Seen {
    Colour by_day, light;  // of a screen, 0 to 1
};
Colour times(Colour c, float by) { return {c[0] * by, c[1] * by, c[2] * by}; }
Colour mixed(Colour a, Colour b, float t) { return {std::lerp(a[0], b[0], t), std::lerp(a[1], b[1], t), std::lerp(a[2], b[2], t)}; }

// A room as one sees it from across the street: its back wall, and round that the ceiling, the floor and the sides.
struct Inside {
    float shade;        // how much of a lamp's light is there
    bool ceiling, back;
    float deep;         // 0 at the window, 1 at the back wall
    float x, y;         // on the back wall, 0 to 1
};
Inside inside(float x, float y, float from, float top) {
    const float left = from, right = 1 - from, low = 0.80F;
    const float aside = x < left ? 1 - x / left : x > right ? 1 - (1 - x) / (1 - right) : 0, above = y < top ? 1 - y / top : 0, below = y > low ? 1 - (1 - y) / (1 - low) : 0;
    const float near = std::max({aside, above, below});
    const bool back = near <= 0;
    return {.shade = back ? 0.85F : above >= near ? 1.0F : below >= near ? 0.45F : 0.7F, .ceiling = !back && above >= near, .back = back, .deep = 1 - near, .x = (x - left) / (right - left), .y = (y - top) / (low - top)};
}

Seen dwelling(int i, int j, float x, float y) {
    const auto own = [&](std::uint32_t kind) { return chance(i, j, 200 + kind); };
    const Inside in = inside(x, y, 0.16F + 0.12F * own(0), 0.16F);
    const Colour paint = mixed({0.30F, 0.27F, 0.23F}, {0.20F, 0.22F, 0.25F}, own(1));
    Seen out{.by_day = times(paint, in.back ? 0.8F : 0.35F + 0.4F * in.deep), .light = {}};
    // Most are dark, and no two of the others are as bright or as yellow as each other.
    const float on = own(2) < 0.60F ? 0.0F : 0.18F + 0.82F * own(3) * own(3);
    const Colour lamp = mixed({1.0F, 0.66F, 0.34F}, {1.0F, 0.88F, 0.70F}, own(4));
    float bright = in.shade * (0.55F + 0.45F * in.deep);
    if (in.back && std::abs(in.x - 0.2F - 0.6F * own(5)) < 0.12F && in.y > 0.25F && in.y < 0.6F) {  // a picture on the wall
        bright *= 0.5F, out.by_day = times(out.by_day, 0.6F);
    }
    if (in.y > 0.72F && std::abs(x - 0.3F - 0.4F * own(6)) < 0.2F) {  // what stands before it
        bright *= 0.3F, out.by_day = times(out.by_day, 0.5F);
    }
    const float away = std::hypot(x - 0.35F - 0.3F * own(7), (y - 0.3F) * 1.2F);
    out.light = times(lamp, on * (bright * 0.55F + 0.9F * std::exp(-away * away * 40)));
    // Blinds, half down or nearly all the way, and curtains.
    const float blind = own(8) < 0.5F ? 0.10F + 0.75F * own(9) : 0, curtain = own(10) < 0.45F ? 0.08F + 0.16F * own(11) : 0;
    const bool slats = own(12) < 0.4F;
    if (y < blind) {
        const float line = slats ? 0.8F + 0.2F * std::sin(y * 64 * kPi) : 1.0F;
        out.by_day = times(mixed({0.74F, 0.71F, 0.63F}, {0.60F, 0.62F, 0.62F}, own(13)), line * 0.85F), out.light = times(lamp, on * 0.42F * line);
    } else if (std::min(x, 1 - x) < curtain) {
        const float fold = 0.8F + 0.2F * std::sin(x * 90);
        out.by_day = times(mixed({0.66F, 0.62F, 0.54F}, {0.45F, 0.32F, 0.28F}, own(14)), fold * 0.8F), out.light = times(lamp, on * 0.34F * fold);
    }
    return out;
}

Seen office(int i, int j, float x, float y) {
    const auto own = [&](std::uint32_t kind) { return chance(i, j, 230 + kind); };
    const Inside in = inside(x, y, 0.02F, 0.34F);
    Seen out{.by_day = times({0.24F, 0.26F, 0.28F}, in.ceiling ? 0.9F : in.back ? 0.5F : 0.35F), .light = {}};
    const bool floor_on = chance(j, 0, 250) < 0.55F;
    const float on = (floor_on ? own(1) < 0.75F : own(1) < 0.12F) ? 0.35F + 0.65F * own(2) : 0.0F;
    const Colour lamp = mixed({1.0F, 0.90F, 0.74F}, {0.86F, 0.95F, 1.0F}, own(3));
    const float apart = in.deep * 3.0F;
    const bool tube = in.ceiling && apart - std::floor(apart) < 0.35F && std::abs(std::fmod(x * 2, 1.0F) - 0.5F) < 0.3F;
    out.light = times(lamp, on * (tube ? 1.0F : in.ceiling ? 0.35F : in.back ? 0.42F : 0.2F));
    if (y > 0.74F - 0.12F * own(4) && std::abs(x - 0.25F - 0.5F * own(5)) < 0.18F) {  // desks and screens
        out.light = times(out.light, 0.25F), out.by_day = times(out.by_day, 0.5F);
    }
    if (own(6) < 0.3F && y < 0.2F + 0.6F * own(7)) {
        const float line = 0.85F + 0.15F * std::sin(y * 80 * kPi);
        out.by_day = times({0.55F, 0.56F, 0.56F}, line * 0.8F), out.light = times(lamp, on * 0.3F * line);
    }
    return out;
}

// The back wall of a shop, full of what it sells: shelves, a counter with its boards, clothes on rails or large pictures.
Seen shop(int i, int j, float x, float y) {
    const auto own = [&](std::uint32_t kind) { return chance(i, j, 260 + kind); };
    constexpr std::array<Colour, 6> kGoods{{{0.80F, 0.25F, 0.20F}, {0.92F, 0.74F, 0.28F}, {0.24F, 0.45F, 0.66F}, {0.35F, 0.60F, 0.38F}, {0.90F, 0.88F, 0.82F}, {0.28F, 0.25F, 0.26F}}};
    const Colour wall = mixed({0.86F, 0.80F, 0.70F}, {0.55F, 0.52F, 0.50F}, own(0));
    const float light = 0.5F + 0.5F * own(1);
    const int kind = static_cast<int>(own(2) * 3.999F);
    Colour seen = wall;
    if (kind == 0 && y > 0.18F) {  // shelves
        constexpr int kShelves = 6, kThings = 22;
        const float row = (y - 0.18F) / 0.82F * kShelves, place = x * kThings;
        const int r = static_cast<int>(row), p = static_cast<int>(place);
        const float high = 0.35F + 0.45F * chance(p + i * 31, r + j * 17, 290);
        const bool thing = row - std::floor(row) > 1 - high && place - std::floor(place) > 0.1F;
        seen = row - std::floor(row) > 0.94F ? Colour{0.75F, 0.73F, 0.70F} : thing ? kGoods[static_cast<std::size_t>(chance(p / 3 + i * 7, r + j * 5, 291) * 5.999F)] : times(wall, 0.5F);
    } else if (kind == 1) {  // a counter, and boards above it with what is to be had
        const int board = static_cast<int>(x * 5);
        const float bx = x * 5 - std::floor(x * 5);
        if (y > 0.16F && y < 0.42F && bx > 0.06F && bx < 0.94F) {
            const bool words = std::fmod(y * 26, 1.0F) < 0.45F && chance(static_cast<int>(x * 70), static_cast<int>(y * 26), 292) > 0.35F;
            seen = words ? Colour{0.95F, 0.93F, 0.85F} : times(kGoods[static_cast<std::size_t>(chance(board + i * 5, j, 293) * 5.999F)], 0.45F);
        } else if (y > 0.66F) {
            seen = y < 0.70F ? Colour{0.9F, 0.88F, 0.84F} : times(kGoods[static_cast<std::size_t>(own(3) * 5.999F)], 0.6F);
        }
    } else if (kind == 2 && y > 0.25F && y < 0.9F) {  // clothes side by side
        constexpr int kClothes = 40;
        const int c = static_cast<int>(x * kClothes);
        const bool gap = std::abs(y - 0.57F) < 0.03F || chance(c / 9, i + j * 8, 294) < 0.2F;
        seen = gap ? times(wall, 0.55F) : times(kGoods[static_cast<std::size_t>(chance(c / 2 + i * 3, j + (y > 0.57F ? 50 : 0), 295) * 5.999F)], 0.55F + 0.4F * chance(c, j, 296));
    } else if (kind == 3) {  // one large picture and a plain wall
        const float from = 0.1F + 0.3F * own(4);
        if (x > from && x < from + 0.45F && y > 0.15F && y < 0.75F) {
            const float wave = 0.5F + 0.5F * std::sin(x * 14 + 6 * own(5) + 5 * std::sin(y * 7 + own(6) * 9));
            seen = mixed(kGoods[static_cast<std::size_t>(own(7) * 5.999F)], kGoods[static_cast<std::size_t>(own(8) * 5.999F)], wave);
        }
    }
    const float spots_ = 0.65F + 0.35F * std::cos((x * 4 - std::floor(x * 4) - 0.5F) * kPi) * std::max(0.0F, 1 - y);
    return {.by_day = times(seen, 0.9F), .light = times({seen[0], seen[1] * 0.95F, seen[2] * 0.85F}, light * spots_)};
}

// A wall with windows, for houses so far away that nobody sees their depth. Each cell is one of them.
Seen facade(int i, int j, float x, float y) {
    const auto own = [&](std::uint32_t kind) { return chance(i, j, 300 + kind); };
    if (x < 0.2F || x > 0.8F || y < 0.22F || y > 0.78F) {
        const float stain = y > 0.78F && x > 0.2F && x < 0.8F ? 0.88F : 1.0F;
        return {.by_day = {stain, stain, stain}, .light = {}};
    }
    const float dark = y < 0.30F || x < 0.24F ? 0.10F : 0.20F + 0.12F * own(0) + (own(1) < 0.3F && y < 0.3F + 0.4F * own(2) ? 0.3F : 0.0F);
    const float on = own(3) < 0.35F ? 0.3F + 0.7F * own(4) : 0;
    return {.by_day = times({0.9F, 1.0F, 1.1F}, dark), .light = times(mixed({1, 0.72F, 0.42F}, {0.95F, 0.95F, 0.9F}, own(5)), on)};
}

}  // namespace

bool has_rooms(Cover cover) { return cover == Cover::rooms || cover == Cover::offices || cover == Cover::shops || cover == Cover::facade; }

Lived make_rooms(Cover cover) {
    if (!has_rooms(cover)) {
        throw std::invalid_argument("nobody lives behind this");
    }
    const auto look = cover == Cover::rooms ? dwelling : cover == Cover::offices ? office : cover == Cover::shops ? shop : facade;
    Lived out{.seen = {kEdge, kEdge, {}}, .glows = {kEdge, kEdge, {}}};
    for (engine::Image* const image : {&out.seen, &out.glows}) {
        image->rgba.reserve(std::size_t{4} * kEdge * kEdge);
    }
    constexpr int kCell = kEdge / kRoomsAcross;
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            const Seen dot = look(x / kCell, y / kCell, (static_cast<float>(x % kCell) + 0.5F) / kCell, (static_cast<float>(y % kCell) + 0.5F) / kCell);
            for (const auto& [image, colour] : {std::pair{&out.seen, dot.by_day}, {&out.glows, dot.light}}) {
                for (const float c : {colour[0], colour[1], colour[2], 1.0F}) {
                    image->rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0F, 1.0F) * 255)));
                }
            }
        }
    }
    return out;
}

engine::NumberImage make_puddles() {
    engine::NumberImage out{.width = kEdge, .height = kEdge, .rgba = {}};
    out.rgba.reserve(std::size_t{4} * kEdge * kEdge);
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            const float u = (static_cast<float>(x) + 0.5F) / kEdge, v = (static_cast<float>(y) + 0.5F) / kEdge;
            const float broad = 0.52F * spots(u, v, 5, 5, 310) + 0.28F * spots(u, v, 13, 13, 311) + 0.14F * spots(u, v, 37, 37, 312) + 0.06F * spots(u, v, 110, 110, 313);
            // Water stands where the road is lowest. Round it the stones are only damp, and the more so the nearer they are.
            const float water = std::clamp((broad - 0.57F) * 22, 0.0F, 1.0F), damp = std::clamp((broad - 0.36F) * 4, 0.0F, 1.0F);
            const float fine = spots(u, v, 400, 400, 314) - 0.5F;
            const float rough = std::lerp(std::lerp(0.74F, 0.40F, damp) + 0.10F * fine, 0.05F, water * water * (3 - 2 * water));
            out.rgba.insert(out.rgba.end(), {0, static_cast<std::uint8_t>(std::lround(std::clamp(rough, 0.0F, 1.0F) * 255)), 0, 255});
        }
    }
    return out;
}

}  // namespace street
