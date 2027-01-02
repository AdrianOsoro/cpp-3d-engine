#include "engine/tools/smooth_street/fronts.hpp"

#include <algorithm>
#include <cmath>

#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/rooms.hpp"
#include "engine/tools/smooth_street/sight.hpp"
#include "engine/tools/smooth_street/trim.hpp"

namespace street {

namespace {

// One row without arches: a strip of glass, as wide as the front, and each bay shows a room of its own.
void glass_strip(Solid& to, const Front& f, const Rows& rows, const FrontStyle& how, float low, float top, int row) {
    const auto lot = static_cast<std::uint32_t>(row);
    const float column = std::floor(chance(rows.seed, lot) * kRoomsAcross), line = std::floor(chance(rows.seed + 1, lot) * kRoomsAcross), edge = 0.01F;
    picture(to, how.glass, {f(0, low, -how.deep), f(rows.wide, low, -how.deep), f(rows.wide, top, -how.deep), f(0, top, -how.deep)},
            {column / kRoomsAcross, (line + edge) / kRoomsAcross, (column + static_cast<float>(rows.bays)) / kRoomsAcross, (line + 1 - edge) / kRoomsAcross});
}

void frame(Solid& to, const Front& f, const Hole& h, const FrontStyle& how) {
    constexpr float kWide = 0.06F, kBar = 0.045F;
    const float back = -how.deep, front = back + 0.07F;
    for (const float x : {h.left, h.right - kWide}) {
        box(to, how.frame, f, {x, h.low, back}, {x + kWide, h.high, front}, kNoBack | kNoBottom | kNoTop);
    }
    for (const float y : {h.low, h.high - kWide}) {
        box(to, how.frame, f, {h.left + kWide, y, back}, {h.right - kWide, y + kWide, front}, kNoBack | kNoSides);
    }
    for (int i = 1; i < how.columns; ++i) {
        const float x = std::lerp(h.left, h.right, static_cast<float>(i) / static_cast<float>(how.columns));
        box(to, how.frame, f, {x - kBar / 2, h.low + kWide, back}, {x + kBar / 2, h.high - kWide, front - 0.02F}, kNoBack | kNoBottom | kNoTop);
    }
    for (int i = 1; i < how.rows; ++i) {
        const float y = std::lerp(h.low, h.high, static_cast<float>(i) / static_cast<float>(how.rows));
        box(to, how.frame, f, {h.left + kWide, y - kBar / 2, back}, {h.right - kWide, y + kBar / 2, front - 0.025F}, kNoBack | kNoSides);
    }
}

void plain_rows(Solid& to, const Front& f, const Rows& rows, const FrontStyle& how) {
    const float bay = rows.wide / static_cast<float>(rows.bays), half = std::min(how.wide, bay - 0.08F) / 2, all = how.storey * static_cast<float>(rows.count);
    const auto middle = [&](int i) { return (static_cast<float>(i) + 0.5F) * bay; };
    for (int i = 0; i <= rows.bays; ++i) {
        const float left = i == 0 ? 0 : middle(i - 1) + half, right = i == rows.bays ? rows.wide : middle(i) - half;
        box(to, how.wall, f, {left, 0, -how.deep}, {right, all, 0}, kNoBack | kNoBottom | kNoTop);
        if (rows.rich && how.pilasters) {
            const float m = i == 0 ? std::min(0.3F, right) : i == rows.bays ? rows.wide - std::min(0.3F, right - left) : (left + right) / 2, wide = std::min(0.28F, (right - left) * 0.42F);
            const float a = std::max(m - wide, 0.0F), b = std::min(m + wide, rows.wide);
            box(to, how.trim, f, {a, 0, 0}, {b, all, 0.13F}, kNoBack);
            box(to, how.trim, f, {a - 0.05F, all - 0.45F, 0}, {b + 0.05F, all - 0.1F, 0.2F}, kNoBack);
        }
    }
    for (int k = 0; k <= rows.count; ++k) {
        const float floor = static_cast<float>(k) * how.storey, low = k == 0 ? 0 : floor - how.storey + how.sill + how.tall, top = k == rows.count ? all : floor + how.sill;
        if (top - low > 0.01F) {
            box(to, how.between, f, {0, low, -how.deep}, {rows.wide, top, -how.proud - 0.01F}, kNoBack | kNoSides);
        }
        if (k == rows.count) {
            break;
        }
        glass_strip(to, f, rows, how, top, top + how.tall, k);
        if (!rows.rich) {
            continue;
        }
        if (how.strings && k > 0) {
            box(to, how.trim, f, {0, floor - 0.12F, 0}, {rows.wide, floor + 0.12F, 0.11F}, kNoBack);
        }
        for (int i = 0; i < rows.bays; ++i) {
            const Hole h{middle(i) - half, middle(i) + half, top, top + how.tall};
            frame(to, f, h, how);
            if (how.sills) {
                box(to, how.trim, f, {h.left - 0.1F, h.low - 0.13F, -how.deep + 0.05F}, {h.right + 0.1F, h.low, 0.12F}, kNoBack);
                streaks(to, f, h.left - 0.12F, h.right + 0.12F, h.low - 0.13F, std::min(1.5F, how.storey * 0.4F), how.pilasters ? 0.016F : 0.012F);
            }
            if (how.hoods) {
                box(to, how.trim, f, {h.left - 0.16F, h.high + 0.02F, -0.02F}, {h.right + 0.16F, h.high + 0.24F, 0.07F}, kNoBack);
                box(to, how.trim, f, {h.left - 0.24F, h.high + 0.24F, -0.02F}, {h.right + 0.24F, h.high + 0.34F, 0.18F}, kNoBack);
            }
        }
    }
}

void arched_row(Solid& to, const Front& f, const Rows& rows, const FrontStyle& how) {
    const float bay = rows.wide / static_cast<float>(rows.bays), half = std::min(how.wide, bay - 0.5F) / 2;
    std::vector<Hole> holes;
    for (int i = 0; i < rows.bays; ++i) {
        const float m = (static_cast<float>(i) + 0.5F) * bay;
        holes.push_back({m - half, m + half, how.sill, how.sill + how.tall + 0.25F, half});
    }
    pierced(to, how.wall, how.trim, f, rows.wide, how.storey, holes, how.deep);
    for (const Hole& h : holes) {
        if (rows.rich) {
            sash(to, f, h, {.frame = how.frame, .glass = how.glass, .columns = how.columns, .rows = how.rows, .back = how.deep - 0.02F});
            arch_band(to, how.trim, f, h, 0.2F, 0.09F), sill(to, how.trim, f, h);
        } else {
            glass(to, how.glass, f, h, how.deep - 0.02F);
        }
    }
    if (rows.rich && how.pilasters) {
        for (int i = 0; i <= rows.bays; ++i) {
            const float m = std::clamp(static_cast<float>(i) * bay, 0.2F, rows.wide - 0.2F);
            box(to, how.trim, f, {m - 0.2F, 0, 0}, {m + 0.2F, how.storey, 0.13F}, kNoBack);
        }
    }
}

// A board in the colours of whoever rents it.
struct Board {
    Stuff ground, words;
};
constexpr std::array<Board, 8> kBoards{{{Stuff::black, Stuff::sign_white}, {Stuff::sign_red, Stuff::sign_white}, {Stuff::sign_blue, Stuff::sign_white}, {Stuff::sign_green, Stuff::sign_white},
                                        {Stuff::white_paint, Stuff::black}, {Stuff::dark_steel, Stuff::sign_yellow}, {Stuff::sign_yellow, Stuff::black}, {Stuff::pub_sign, Stuff::gilt}}};

void inside_of(Solid& to, const Front& f, float left, float right, float low, float high, const Shop& shop) {
    constexpr float kDeep = 3.2F;
    const float column = std::floor(chance(shop.seed, 11) * kRoomsAcross), row = std::floor(chance(shop.seed, 12) * kRoomsAcross), edge = 0.01F;
    picture(to, Stuff::shop_goods, {f(left, low, -kDeep), f(right, low, -kDeep), f(right, high, -kDeep), f(left, high, -kDeep)}, {(column + edge) / kRoomsAcross, (row + edge) / kRoomsAcross, (column + 1 - edge) / kRoomsAcross, (row + 1 - edge) / kRoomsAcross});
    face(to, Stuff::shop_dark, {f(left, low, -0.1F), f(right, low, -0.1F), f(right, low, -kDeep), f(left, low, -kDeep)});
    face(to, Stuff::white_paint, {f(left, high, -kDeep), f(right, high, -kDeep), f(right, high, -0.1F), f(left, high, -0.1F)});
    face(to, Stuff::shop_dark, {f(left, low, -0.1F), f(left, low, -kDeep), f(left, high, -kDeep), f(left, high, -0.1F)});
    face(to, Stuff::shop_dark, {f(right, low, -kDeep), f(right, low, -0.1F), f(right, high, -0.1F), f(right, high, -kDeep)});
    // What stands in the window, and a strip of light above it.
    const int things = 1 + static_cast<int>(chance(shop.seed, 13) * 3);
    for (int i = 0; i < things; ++i) {
        const auto n = static_cast<std::uint32_t>(i);
        const float x = std::lerp(left + 0.5F, right - 0.9F, chance(shop.seed + n, 14)), high_ = 0.7F + 0.8F * chance(shop.seed + n, 15);
        const Stuff stuff = kBoards[static_cast<std::size_t>(chance(shop.seed + n, 16) * 7.99F)].ground;
        box(to, stuff, f, {x, low, -1.3F}, {x + 0.45F, low + high_, -0.85F}, kNoBottom);
    }
    box(to, Stuff::lamp_glass, f, {left + 0.4F, high - 0.06F, -1.2F}, {right - 0.4F, high - 0.01F, -1.05F}, kNoTop);
}

}  // namespace

void windows(Solid& to, const Front& f, const Rows& rows, const FrontStyle& how) {
    if (rows.arched < 0 || rows.arched >= rows.count) {
        plain_rows(to, f, rows, how);
        return;
    }
    Rows part = rows;
    part.count = rows.arched, part.arched = -1;
    if (part.count > 0) {
        plain_rows(to, f, part, how);
    }
    const auto above = static_cast<float>(rows.arched);
    arched_row(to, f.moved(0, above * how.storey, 0), rows, how);
    part.count = rows.count - rows.arched - 1, part.seed += 77;
    if (part.count > 0) {
        plain_rows(to, f.moved(0, (above + 1) * how.storey, 0), part, how);
    }
}

void shop_front(Solid& to, const Front& f, const Shop& shop, const FrontStyle& how) {
    constexpr float kPost = 0.28F, kRiser = 0.45F, kBoardHigh = 0.75F, kBack = 0.14F;
    const float head = std::min(shop.high - 1.15F, 3.1F), left = kPost, right = shop.wide - kPost;
    const Board board = kBoards[static_cast<std::size_t>(chance(shop.seed, 17) * 7.99F)];
    for (const float x : {0.0F, right}) {
        box(to, how.wall, f, {x, 0, -0.4F}, {x + kPost, shop.high, 0}, kNoBack | kNoBottom | kNoTop);
    }
    box(to, how.wall, f, {left, head, -0.4F}, {right, shop.high, -0.02F}, kNoBack | kNoSides | kNoTop);
    // The door stands at one side, and goes down to the footpath.
    const bool door_left = chance(shop.seed, 18) < 0.5F;
    const float door = 1.1F, from = door_left ? left + door : left, into = door_left ? right : right - door, door_from = door_left ? left : into;
    box(to, chance(shop.seed, 19) < 0.5F ? Stuff::pub_tile : Stuff::front_dark, f, {from, 0, -kBack - 0.1F}, {into, kRiser, -0.06F}, kNoBack | kNoBottom);
    face(to, Stuff::shop_glass, {f(from, kRiser, -kBack), f(into, kRiser, -kBack), f(into, head, -kBack), f(from, head, -kBack)});
    face(to, Stuff::shop_glass, {f(door_from, 0.05F, -kBack), f(door_from + door, 0.05F, -kBack), f(door_from + door, head, -kBack), f(door_from, head, -kBack)});
    const int panes = std::max(1, static_cast<int>(std::lround((into - from) / 1.9F)));
    for (int i = 0; i <= panes; ++i) {
        const float x = std::lerp(from, into, static_cast<float>(i) / static_cast<float>(panes));
        box(to, Stuff::dark_steel, f, {x - 0.03F, kRiser, -kBack - 0.03F}, {x + 0.03F, head, -kBack + 0.04F}, kNoBottom | kNoTop);
    }
    box(to, Stuff::dark_steel, f, {left, head - 0.5F, -kBack - 0.02F}, {right, head - 0.44F, -kBack + 0.04F}, kNoSides);
    inside_of(to, f, left, right, 0.02F, head, shop);
    const float deep = shop.awning > 0 ? shop.awning : 0.12F, low = head + 0.1F;
    if (shop.awning > 0) {  // it hangs from the wall by rods
        box(to, Stuff::front_grey, f, {0, low + 0.1F, -0.02F}, {shop.wide, low + 0.28F, shop.awning - 0.05F}, kNoBack);
        box(to, Stuff::lamp_glass, f, {shop.wide * 0.3F, low + 0.06F, shop.awning * 0.5F - 0.06F}, {shop.wide * 0.7F, low + 0.1F, shop.awning * 0.5F + 0.06F}, kNoTop);
        bar(to, Stuff::dark_steel, f(0.15F, low + 0.28F, shop.awning - 0.25F), f(0.15F, low + 2.3F, 0), 0.02F, 6);
    }
    box(to, board.ground, f, {0.02F, low, deep - 0.06F}, {shop.wide - 0.02F, low + kBoardHigh, deep}, shop.awning > 0 ? 0U : static_cast<unsigned>(kNoBack));
    if (!shop.name.empty()) {
        float high = 0.40F;
        high *= std::min(1.0F, (shop.wide - 0.8F) / width_of(shop.name, high));
        write(to, board.words, f.moved(shop.wide / 2, low + (kBoardHigh - high) / 2, deep), shop.name, high, 0.025F);
    }
}

}  // namespace street
