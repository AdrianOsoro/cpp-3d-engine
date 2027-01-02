// The corner house across from the station: Young and Jackson's, in the Princes Bridge Hotel, and its neighbour to the west. Outlines and heights were measured; its fronts by eye.
#include <algorithm>
#include <array>
#include <cmath>

#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/signs.hpp"
#include "engine/tools/smooth_street/town.hpp"
#include "engine/tools/smooth_street/trim.hpp"

namespace street {

namespace {

// Heights over the footpath at the corner.
constexpr double kFoot = 7.55;
constexpr float kDown = -0.8F, kTiles = 1.75F, kSpring = 2.55F, kBoard = 3.75F, kBoardTop = 4.45F, kGround = 4.95F, kUpper = 7.9F, kCornice = 10.35F, kTop = 11.4F;

// An iron railing before a window, bellied out a little.
void railing(Solid& to, const Front& f, float left, float right, float low) {
    constexpr float kHigh = 0.75F, kOut = 0.38F;
    for (const float y : {0.05F, 0.38F, kHigh}) {
        bars(to, Stuff::pub_green, std::array{f(left, low + y, 0), f(left, low + y, kOut), f(right, low + y, kOut), f(right, low + y, 0)}, y > 0.5F ? 0.028F : 0.018F, 5);
    }
    const int count = std::max(2, static_cast<int>((right - left) / 0.14F));
    for (int i = 0; i <= count; ++i) {
        const float x = std::lerp(left, right, static_cast<float>(i) / static_cast<float>(count));
        bar(to, Stuff::pub_green, f(x, low, kOut), f(x, low + kHigh + (i % 2 == 0 ? 0.1F : 0), kOut), 0.011F, 4);
        if (i < count && i % 2 == 0) {  // rings between the bars
            const Front at = f.moved(x + (right - left) / static_cast<float>(count), low + 0.56F, kOut);
            turned(to, Stuff::pub_green, {at.at, f.right, f.out, f.up * -1}, {{0.10F, -0.01F}, {0.115F, 0.012F}, {0.085F, 0.012F}, {0.08F, -0.01F}}, 10);
        }
    }
    box(to, Stuff::pub_green, f, {left, low - 0.06F, 0}, {right, low, kOut}, kNoBack);
}

void quoins(Solid& to, const Front& f, float x, float from, float into) {
    for (float y = from; y + 0.3F < into; y += 0.44F) {
        const float wide = std::fmod((y - from) / 0.44F, 2.0F) < 0.5F ? 0.42F : 0.28F;
        box(to, Stuff::pub_render, f, {x - wide, y, 0}, {x + wide, y + 0.38F, 0.06F}, kNoBack);
    }
}

void front(Solid& to, const Front& f, float wide, int bays, std::string_view words, bool corner) {
    const float step = wide / static_cast<float>(bays), half = corner ? step * 0.33F : std::min(step * 0.31F, 1.0F);
    std::vector<Hole> ground, first, second;
    for (int i = 0; i < bays; ++i) {
        const float x = (static_cast<float>(i) + 0.5F) * step;
        const bool door = corner || (!corner && bays > 6 && i == bays - 2);
        ground.push_back({x - half, x + half, door ? 0.15F - kDown : 0.75F - kDown, kSpring + half - kDown, half});
        if (corner || i % 2 == 0) {
            const float w = corner ? 0.95F : 0.68F;
            first.push_back({x - w, x + w, 0.35F, 2.45F});
            second.push_back({x - w, x + w, 0.35F, 2.0F});
        } else {
            first.push_back({x - 0.42F, x + 0.42F, 0.55F, 2.5F, 0.42F});
            second.push_back({x - 0.42F, x + 0.42F, 0.55F, 2.05F, 0.42F});
        }
    }
    const Front low = f.moved(0, kDown, 0);
    pierced(to, Stuff::pub_render, Stuff::pub_render, low, wide, kBoard - kDown, ground, 0.35F);
    for (std::size_t i = 0; i < ground.size(); ++i) {
        const Hole& hole = ground[i];
        const Hole own{hole.left, hole.right, hole.low + kDown, hole.high + kDown, hole.rise};
        sash(to, f, own, {.frame = Stuff::bin_green, .glass = i % 3 == 0 ? Stuff::station_glass : Stuff::window_lit, .columns = corner ? 2 : 1, .rows = 2, .back = 0.3F, .wide = 0.10F});
        arch_band(to, Stuff::pub_render, f, own, 0.26F, 0.10F);
        box(to, Stuff::pub_render, f, {(hole.left + hole.right) / 2 - 0.13F, own.high - 0.05F, 0}, {(hole.left + hole.right) / 2 + 0.13F, own.high + 0.42F, 0.18F}, kNoBack);
    }
    // Red tiles on the piers below, with a band of a pattern; a capital on each where the arches begin.
    for (int i = 0; i <= bays; ++i) {
        const float left = i == 0 ? 0 : ground[static_cast<std::size_t>(i) - 1].right, right = i == bays ? wide : ground[static_cast<std::size_t>(i)].left;
        slab(to, Stuff::base_stone, f, left - 0.03F, right + 0.03F, kDown, 0.25F, 0.10F);
        slab(to, Stuff::pub_tile, f, left - 0.02F, right + 0.02F, 0.25F, kTiles, 0.06F);
        slab(to, Stuff::gilt, f, left - 0.02F, right + 0.02F, kTiles - 0.42F, kTiles - 0.30F, 0.07F);
        slab(to, Stuff::pub_render, f, left - 0.08F, right + 0.08F, kSpring - 0.32F, kSpring - 0.08F, 0.10F);
        slab(to, Stuff::pub_render, f, left - 0.12F, right + 0.12F, kSpring - 0.08F, kSpring, 0.15F);
    }
    for (const Hole& hole : ground) {
        if (hole.low + kDown > 0.5F) {
            slab(to, Stuff::pub_tile, f, hole.left, hole.right, kDown, 0.72F, 0.015F);
        }
    }
    slab(to, Stuff::pub_sign, f, 0, wide, kBoard, kBoardTop, 0.05F);
    slab(to, Stuff::gilt, f, 0, wide, kBoard + 0.05F, kBoard + 0.08F, 0.06F), slab(to, Stuff::gilt, f, 0, wide, kBoardTop - 0.08F, kBoardTop - 0.05F, 0.06F);
    if (!words.empty()) {
        write(to, Stuff::gilt, f.moved(wide / 2, kBoard + 0.16F, 0.05F), words, 0.38F, 0.04F, 1.25F, 0.17F);
    }
    dentils(to, Stuff::pub_render, f, 0, wide, kBoardTop, kBoardTop + 0.14F, 0.14F, 0.2F);
    const auto storey = [&](float from, float into, std::span<const Hole> holes) {
        const Front own = f.moved(0, from, 0);
        pierced(to, Stuff::pub_render, Stuff::pub_green, own, wide, into - from, holes, 0.2F);
        for (const Hole& hole : holes) {
            sash(to, own, hole, {.frame = Stuff::pub_green, .glass = Stuff::station_glass, .columns = 2, .rows = hole.rise > 0 ? 2 : 3, .back = 0.2F, .wide = 0.10F, .bar = 0.04F});
            railing(to, own, hole.left - 0.14F, hole.right + 0.14F, hole.low - 0.1F);
            slab(to, Stuff::pub_render, own, hole.left - 0.14F, hole.right + 0.14F, hole.high + 0.05F, hole.high + 0.19F, 0.14F);
        }
    };
    storey(kBoard, kGround, std::vector<Hole>{});
    storey(kGround, kUpper, first), storey(kUpper, kCornice, second);
    slab(to, Stuff::pub_render, f, 0, wide, kUpper - 0.12F, kUpper + 0.06F, 0.10F);
    dentils(to, Stuff::pub_render, f, 0, wide, kCornice - 0.18F, kCornice + 0.05F, 0.28F, 0.42F);
    slab(to, Stuff::pub_render, f, 0, wide, kCornice, kTop, 0.03F);
    quoins(to, f, 0.5F, kGround + 0.15F, kCornice - 0.3F), quoins(to, f, wide - 0.5F, kGround + 0.15F, kCornice - 0.3F);
}

}  // namespace

void build_corner_house(Town& to) {
    Built house{.name = "corner house", .solid = {}};
    Solid& s = house.solid;
    // The corner is cut off a little wider than it was measured, so that its door has room.
    constexpr double kSouth = -28.9, kEast = -11.0, kWest = -41.4, kNorth = -46.2, kCut = 2.3;
    const Point a = in_grid(kWest, kSouth), b = in_grid(kEast - kCut, kSouth), c = in_grid(kEast, kSouth - kCut), d = in_grid(kEast, kNorth), e = in_grid(kWest, kNorth);
    front(s, front_along(a, b, kFoot), static_cast<float>(length(b - a)), 11, sign("pub south"), false);
    front(s, front_along(b, c, kFoot), static_cast<float>(length(c - b)), 1, {}, true);
    front(s, front_along(c, d, kFoot), static_cast<float>(length(d - c)), 6, sign("pub east"), false);
    walls(s, Stuff::pub_render, std::array{d, e, in_grid((kEast + kWest) / 2, kNorth + 3)}, kFoot - 1, kFoot + static_cast<double>(kTop));
    const std::array path{a, b, c, d};
    moulding(s, Stuff::pub_render, path, false, kFoot + static_cast<double>(kBoardTop) + 0.1, sized(kCorniceLine, 0.45F, 0.42F));
    moulding(s, Stuff::pub_render, path, false, kFoot + static_cast<double>(kCornice), sized(kCorniceLine, 0.62F, 0.5F));
    moulding(s, Stuff::pub_render, path, false, kFoot + static_cast<double>(kTop) - 0.2, sized(kStringLine, 0.9F, 0.8F));
    const std::array plan{a, b, c, d, e};
    const double roof = kFoot + static_cast<double>(kTop) - 0.5;
    lid(s, Stuff::roof, plan, {}, roof);
    // Low gables over the parapet, one with the year.
    for (const double u : {-34.0, -21.0}) {
        const Front f = front_along(in_grid(u - 2.2, kSouth), in_grid(u + 2.2, kSouth), kFoot + static_cast<double>(kTop));
        face(s, Stuff::pub_render, {f(0, 0, 0.1F), f(4.4F, 0, 0.1F), f(2.2F, 1.15F, 0.1F)}), face(s, Stuff::pub_render, {f(4.4F, 0, -0.3F), f(0, 0, -0.3F), f(2.2F, 1.15F, -0.3F)});
        bar(s, Stuff::pub_render, f(-0.1F, 0, -0.1F), f(2.2F, 1.2F, -0.1F), 0.16F, 4), bar(s, Stuff::pub_render, f(4.5F, 0, -0.1F), f(2.2F, 1.2F, -0.1F), 0.16F, 4);
    }
    const Front corner = front_along(b, c, kFoot + static_cast<double>(kTop));
    const float wide = static_cast<float>(length(c - b));
    slab(s, Stuff::pub_render, corner, 0.2F, wide - 0.2F, 0, 0.75F, 0.05F);
    write(s, Stuff::gilt, corner.moved(wide / 2, 0.22F, 0.05F), sign("pub year"), 0.3F);
    // Boards above the roof, on a frame of steel; what they show is ours.
    const Front board = front_along(in_grid(-38, kSouth - 2.5), in_grid(-15, kSouth - 2.5), roof + 1.3);
    box(s, Stuff::dark_steel, board, {0, 0, -0.4F}, {23, 4.6F, 0});
    box(s, Stuff::pub_sign, board, {0.15F, 0.15F, 0}, {22.85F, 4.45F, 0.05F}, kNoBack);
    write(s, Stuff::sign_white, board.moved(11.5F, 1.55F, 0.05F), sign("pub high"), 1.45F, 0.06F, 1.0F, 0.17F);
    for (float x = 1; x < 23; x += 3) {
        bar(s, Stuff::dark_steel, board(x, -1.3F, -0.3F), board(x, 0, -0.3F), 0.06F, 5), bar(s, Stuff::dark_steel, board(x, 3.2F, -0.4F), board(x, -1.3F, -2.6F), 0.05F, 5);
    }
    to.built.push_back(std::move(house));
}

}  // namespace street
