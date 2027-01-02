#include <array>
#include <cmath>

#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/signs.hpp"
#include "engine/tools/smooth_street/station.hpp"

namespace street {

namespace {

// Heights over the footpath.
constexpr float kPlinth = 3.1F, kCornice = 16.0F, kCorniceTop = 17.0F, kParapet = 19.0F, kFoot = -1.5F;
constexpr Hole kArch{3.78F, 12.92F, 0, 8.57F, 4.57F};
constexpr float kFloor = 1.25F;  // of the hall, up the steps
constexpr int kSteps = 8;
const Point kArchLeft = in_grid(-24.0, 16.0), kArchRight = in_grid(-35.7, 4.1);

const Sash kDarkSash{.frame = Stuff::render_plain, .glass = Stuff::station_glass, .columns = 2, .rows = 2, .back = 0.3F};

// What goes round the whole front at the height of the roof: cornice and parapet.
void crown(Solid& to, std::span<const Point> path, bool closed) {
    moulding(to, Stuff::render_plain, path, closed, kStationLevel + kCornice, sized(kCorniceLine, 1.15F, 1.0F));
}

// The great arch: sign, clocks and boards, and coloured glass over them.
void fill_arch(Solid& to, const Front& f) {
    constexpr float kBack = 0.85F, kBeam = 4.98F, kBeamTop = 5.55F, kClocks = 4.66F, kBoardLow = 3.72F, kBoardHigh = 4.33F;
    constexpr float kMiddle = (kArch.left + kArch.right) / 2;
    const auto half_at = [&](float y) { return y <= kArch.high - kArch.rise ? kArch.rise : std::sqrt(std::max(kArch.rise * kArch.rise - (y - kArch.high + kArch.rise) * (y - kArch.high + kArch.rise), 0.0F)); };
    // The glass: what the beam leaves of the half circle.
    std::vector<Vec3> glass;
    for (int i = 0; i <= 28; ++i) {
        const float low = std::asin((kBeamTop - kArch.high + kArch.rise) / kArch.rise), a = std::lerp(low, 3.14159265F - low, static_cast<float>(i) / 28);
        glass.push_back(f(kMiddle + kArch.rise * std::cos(a), kArch.high - kArch.rise + kArch.rise * std::sin(a), -kBack));
    }
    face(to, Stuff::stained_glass, glass);
    for (int i = -3; i <= 2; ++i) {  // six small columns before it
        const float x = kMiddle + (static_cast<float>(i) + 0.5F) * 1.32F, top = kArch.high - kArch.rise + half_at(0) * std::sqrt(1 - std::pow((x - kMiddle) / kArch.rise, 2.0F));
        turned(to, Stuff::render_plain, f.moved(x, kBeamTop, -kBack + 0.12F), {{0.14F, 0}, {0.10F, 0.15F}, {0.13F, 0.4F}, {0.07F, 0.55F}, {0.065F, top - kBeamTop - 0.2F}, {0.13F, top - kBeamTop - 0.05F}, {0.13F, top - kBeamTop}}, 10);
    }
    for (int i = 1; i <= 2; ++i) {
        const float y = kBeamTop + static_cast<float>(i) * 0.95F, half = half_at(y);
        box(to, Stuff::green_iron, f, {kMiddle - half, y - 0.025F, -kBack}, {kMiddle + half, y + 0.025F, -kBack + 0.05F}, kNoBack | kNoSides);
    }
    box(to, Stuff::green_iron, f, {kArch.left, kBoardHigh, -kBack - 0.25F}, {kArch.right, kBeamTop, -kBack + 0.10F});
    box(to, Stuff::green_iron, f, {kArch.left, kBeamTop - 0.10F, -kBack}, {kArch.right, kBeamTop, -kBack + 0.28F});
    box(to, Stuff::green_iron, f, {kArch.left, kBeam - 0.06F, -kBack}, {kArch.right, kBeam + 0.02F, -kBack + 0.24F});
    write(to, Stuff::gilt, f.moved(kMiddle, kBeam + 0.10F, -kBack + 0.14F), sign("station"), 0.36F, 0.05F, 1.10F);
    constexpr int kLines = 9;
    constexpr std::array<double, kLines> kTimes{1.72, 1.93, 2.08, 1.80, 2.25, 1.97, 2.13, 1.85, 2.42};  // when the next train goes
    const float step = (kArch.right - kArch.left) / kLines;
    for (int i = 0; i < kLines; ++i) {
        const float x = kArch.left + (static_cast<float>(i) + 0.5F) * step;
        clock(to, f.moved(x, kClocks, -kBack + 0.11F), 0.25F, kTimes[static_cast<std::size_t>(i)], Stuff::black);
        picture(to, Stuff::line_board, {f(x - step * 0.47F, kBoardLow, -kBack + 0.11F), f(x + step * 0.47F, kBoardLow, -kBack + 0.11F), f(x + step * 0.47F, kBoardHigh - 0.02F, -kBack + 0.11F), f(x - step * 0.47F, kBoardHigh - 0.02F, -kBack + 0.11F)});
    }
    box(to, Stuff::green_iron, f, {kArch.left, 3.45F, -kBack - 0.1F}, {kArch.right, kBoardHigh, -kBack + 0.10F});
    for (const float x : {kMiddle - 2.3F, kMiddle + 2.3F}) {
        box(to, Stuff::green_iron, f, {x - 0.09F, kFoot, -kBack - 0.06F}, {x + 0.09F, 3.45F, -kBack + 0.06F}, kNoBottom);
    }
}

void build_steps(Solid& to, const Front& f) {
    for (int i = 0; i < kSteps; ++i) {
        const float z = -0.1F - 0.34F * static_cast<float>(i), y = kFloor * static_cast<float>(i + 1) / kSteps;
        face(to, Stuff::base_stone, {f(kArch.left, y - kFloor / kSteps, z), f(kArch.right, y - kFloor / kSteps, z), f(kArch.right, y, z), f(kArch.left, y, z)});
        face(to, Stuff::base_stone, {f(kArch.left, y, z), f(kArch.right, y, z), f(kArch.right, y, z - 0.34F), f(kArch.left, y, z - 0.34F)});
    }
    for (const float x : {5.9F, 8.35F, 10.8F}) {  // rails of steel between those who go up and those who come down
        bar(to, Stuff::gilt, f(x, 1.0F, -0.1F), f(x, 1.0F + kFloor, -2.8F), 0.025F);
        bar(to, Stuff::gilt, f(x, 0, -0.1F), f(x, 1.0F, -0.1F), 0.025F), bar(to, Stuff::gilt, f(x, kFloor, -2.8F), f(x, 1.0F + kFloor, -2.8F), 0.025F);
    }
    // The hall: a deep room, not very bright, with the boards of the trains on its far wall.
    constexpr float kDeep = 17, kHigh = 6.4F, kWide = 2.2F;
    const float back = -2.8F - kDeep, low = kFloor, left = kArch.left - kWide, right = kArch.right + kWide;
    face(to, Stuff::paving, {f(left, low, -2.5F), f(right, low, -2.5F), f(right, low, back), f(left, low, back)});
    face(to, Stuff::hall_dark, {f(left, low, back), f(right, low, back), f(right, kHigh, back), f(left, kHigh, back)});
    face(to, Stuff::hall_dark, {f(left, low, -0.85F), f(left, low, back), f(left, kHigh, back), f(left, kHigh, -0.85F)});
    face(to, Stuff::hall_dark, {f(right, low, back), f(right, low, -0.85F), f(right, kHigh, -0.85F), f(right, kHigh, back)});
    face(to, Stuff::hall_dark, {f(left, kHigh, -0.85F), f(left, kHigh, back), f(right, kHigh, back), f(right, kHigh, -0.85F)});
    for (int i = 0; i < 5; ++i) {
        const float x = 3.4F + static_cast<float>(i) * 2.2F;
        box(to, Stuff::screen, f, {x, 3.9F, back + 0.05F}, {x + 1.7F, 5.0F, back + 0.15F}, kNoBack);
        box(to, Stuff::lamp_glass, f, {x + 0.4F, kHigh - 0.06F, -9}, {x + 1.2F, kHigh - 0.02F, -7.6F}, kNoBack);
        box(to, Stuff::dark_steel, f, {x + 0.2F, low, back + 3}, {x + 0.5F, low + 1.1F, back + 4.6F}, kNoBottom);  // the gates
    }
}

void build_pediment(Solid& to, const Front& f, float wide) {
    // A low gable over the cornice, with a clock in its middle and a block with a round cap at each end.
    constexpr float kLeft = 2.5F, kBase = kCornice + 0.35F, kTop = 20.3F;
    const float middle = wide / 2, right = wide - kLeft, flat = -0.5F;
    face(to, Stuff::render_plain, {f(kLeft, kBase, 0.35F), f(right, kBase, 0.35F), f(middle, kTop - 0.3F, 0.35F)});
    for (const float side : {-1.0F, 1.0F}) {
        const Vec3 from = f(middle + side * (middle - kLeft + 0.7F), kBase, 0), into = f(middle, kTop, 0);
        // The raking cornice, in three steps.
        for (const auto& [low, high, out] : {std::array{-0.62F, -0.36F, 0.60F}, {-0.36F, -0.16F, 0.95F}, {-0.16F, 0.0F, 1.15F}}) {
            const Vec3 a = from + f.up * low, b = into + f.up * low, c = into + f.up * high, d = from + f.up * high, o = f.out * out, n = f.out * flat;
            if (side < 0) {
                face(to, Stuff::render_plain, {a + o, b + o, c + o, d + o}), face(to, Stuff::render_plain, {d + o, c + o, c + n, d + n}), face(to, Stuff::render_plain, {a + n, b + n, b + o, a + o});
            } else {
                face(to, Stuff::render_plain, {b + o, a + o, d + o, c + o}), face(to, Stuff::render_plain, {c + o, d + o, d + n, c + n}), face(to, Stuff::render_plain, {b + n, a + n, a + o, b + o});
            }
        }
        for (int i = 0; i < 11; ++i) {  // dentils that climb with it
            const float t = (static_cast<float>(i) + 0.7F) / 11.5F, x = std::lerp(middle + side * (middle - kLeft), middle, t), y = std::lerp(kBase, kTop, t) - 0.9F;
            if (std::abs(x - middle) > 1.7F) {
                box(to, Stuff::render_plain, f, {x - 0.13F, y, 0.3F}, {x + 0.13F, y + 0.24F, 0.62F}, kNoBack);
            }
        }
        const float x = middle + side * (middle - 1.15F);
        box(to, Stuff::render_plain, f, {x - 1.05F, kCorniceTop, -1.9F}, {x + 1.05F, 19.3F, 0.25F}, kNoBottom);
        box(to, Stuff::render_plain, f, {x - 1.2F, 19.3F, -2.05F}, {x + 1.2F, 19.6F, 0.4F});
        turned(to, Stuff::render_plain, f.moved(x, 19.6F, -0.85F), {{1.02F, 0}, {1.02F, 0.55F}, {1.12F, 0.62F}, {1.12F, 0.78F}, {0.98F, 0.82F}, {0.90F, 1.15F}, {0.62F, 1.5F}, {0, 1.68F}}, 24);
        box(to, Stuff::render_plain, f, {x - 0.45F, 17.5F, 0.25F}, {x + 0.45F, 18.9F, 0.42F}, kNoBack);
    }
    box(to, Stuff::render_plain, f, {kLeft, kCorniceTop - 0.4F, -3.4F}, {right, kCorniceTop + 1.4F, flat}, kNoBottom);
    const Front at = f.moved(middle, kCornice + 1.05F, 0.38F);
    turned(to, Stuff::render_plain, {at.at, f.right, f.out, f.up * -1}, {{1.62F, 0}, {1.62F, 0.5F}, {1.45F, 0.68F}, {1.2F, 0.66F}, {1.12F, 0.5F}}, 36);
    clock(to, at.moved(0, 0, 0.46F), 1.05F, 14.58, Stuff::render_plain);
    for (const float side : {-1.0F, 1.0F}) {  // scrolls beside it
        bars(to, Stuff::render_plain, std::array{at(side * 1.6F, 0.9F, 0.25F), at(side * 2.1F, 0.5F, 0.25F), at(side * 2.3F, 0, 0.25F), at(side * 2.8F, -0.35F, 0.25F), at(side * 3.5F, -0.45F, 0.25F)}, 0.16F, 8);
    }
}

void build_middle(Solid& to) {
    const Point left = kArchLeft, right = kArchRight;
    const Front f = front_along(left, right, kStationLevel);
    const auto wide = static_cast<float>(length(right - left));
    constexpr float kOut = 0.35F, kPier = 2.75F, kString = 11.3F;
    // The wall with the arch, and over it the row of four windows between dark columns.
    std::array<Hole, 5> holes;
    holes[0] = kArch;
    constexpr float kWindows = 3.9F, kEach = 2.22F;
    for (int i = 0; i < 4; ++i) {
        const float x = kWindows + static_cast<float>(i) * kEach;
        holes[static_cast<std::size_t>(i) + 1] = {x + 0.38F, x + kEach - 0.38F, 12.15F, 14.2F};
    }
    const Front lower = f.moved(0, 0, 0);
    pierced(to, Stuff::render, Stuff::render_plain, lower, wide, 11.6F, {holes.data(), 1}, 0.9F);
    const Front upper = f.moved(0, 11.6F, 0);
    std::array<Hole, 4> up;
    for (std::size_t i = 0; i < 4; ++i) {
        up[i] = holes[i + 1], up[i].low -= 11.6F, up[i].high -= 11.6F;
    }
    pierced(to, Stuff::render_plain, Stuff::render_plain, upper, wide, kCornice - 11.6F, up, 0.3F);
    for (const Hole& hole : up) {
        sash(to, upper, hole, {.frame = Stuff::green_iron, .glass = Stuff::station_glass, .columns = 1, .rows = 3, .back = 0.3F});
    }
    for (int i = 0; i <= 4; ++i) {
        column(to, Stuff::base_stone, Stuff::render_plain, f.moved(kWindows + static_cast<float>(i) * kEach, 11.75F, 0.34F), 0.27F, 2.75F);
    }
    slab(to, Stuff::render_plain, f, kPier, wide - kPier, 11.45F, 11.75F, 0.75F);
    slab(to, Stuff::render_plain, f, kPier, wide - kPier, 14.5F, 15.1F, 0.72F);
    arch_band(to, Stuff::render_plain, f, kArch, 1.05F, 0.22F, 14);
    box(to, Stuff::render_plain, f, {wide / 2 - 0.42F, 8.4F, 0}, {wide / 2 + 0.42F, 10.0F, 0.5F}, kNoBack);
    for (const float side : {-1.0F, 1.0F}) {  // shields in the corners over the arch
        const Front at = f.moved(wide / 2 + side * 4.55F, 9.3F, 0);
        turned(to, Stuff::render_plain, {at.at, f.right, f.out, f.up * -1}, {{0.75F, 0}, {0.72F, 0.16F}, {0.5F, 0.2F}, {0.42F, 0.12F}, {0, 0.22F}}, 20);
        bars(to, Stuff::render_plain, std::array{at(side * 0.5F, 0.6F, 0.1F), at(side * 0.2F, 0.95F, 0.1F), at(side * -0.5F, 1.0F, 0.1F), at(side * -1.0F, 0.8F, 0.08F)}, 0.10F);
    }
    // A broad pier at each side.
    for (const float x : {0.0F, wide - kPier}) {
        slab(to, Stuff::render, f, x, x + kPier, kPlinth, kCornice, kOut);
        slab(to, Stuff::base_stone, f, x - 0.08F, x + kPier + 0.08F, kFoot, kPlinth, kOut + 0.10F);
        slab(to, Stuff::render_plain, f, x, x + kPier, kString + 2.3F, kString + 3.1F, kOut + 0.12F);
        for (int i = 0; i < 4; ++i) {  // leaves of its head, as one sees them from the street: small rolls
            const float u = x + 0.35F + static_cast<float>(i) * (kPier - 0.7F) / 3;
            turned(to, Stuff::render_plain, f.moved(u, kString + 2.3F, kOut + 0.16F), {{0.05F, 0}, {0.17F, 0.35F}, {0.12F, 0.55F}, {0.2F, 0.78F}, {0, 0.8F}}, 8);
        }
    }
    dentils(to, Stuff::render_plain, f, 0.1F, wide - 0.1F, 15.55F, 16.1F, 0.62F, 0.62F);
    slab(to, Stuff::render_plain, f, 0, wide, 15.1F, 15.4F, kOut + 0.16F);
    fill_arch(to, f);
    build_steps(to, f);
    build_pediment(to, f, wide);
}

// A bay beside it: brick between two broad piers, a doorway below, three windows over it, and an arch at the top.
void build_wing(Solid& to, Point from, Point into, float pier, bool door) {
    const Front f = front_along(from, into, kStationLevel);
    const auto wide = static_cast<float>(length(into - from));
    const float middle = wide / 2, half = std::min(1.95F, (wide - 2 * pier) / 2 - 0.25F);
    const std::array<Hole, 1> below{{{middle - half, middle + half, door ? kFoot + 1.5F : 1.1F, door ? 4.6F : 4.3F, door ? half * 0.95F : 0.0F}}};
    pierced(to, Stuff::render, Stuff::render_plain, f, wide, 6.6F, below, 0.4F);
    if (door) {
        box(to, Stuff::hall_dark, f, {middle - half, kFoot, -1.4F}, {middle + half, 4.6F, -1.2F}, kNoBack);
        box(to, Stuff::line_board, f, {middle - half, 2.75F, -0.35F}, {middle + half, 3.0F, -0.25F});
        for (int i = 0; i < 4; ++i) {
            clock(to, f.moved(middle + (static_cast<float>(i) - 1.5F) * half * 0.48F, 3.3F, -0.3F), 0.22F, 1.7 + 0.13 * i, Stuff::black);
        }
        arch_band(to, Stuff::render_plain, f, below[0], 0.55F, 0.14F, 9);
    } else {
        sash(to, f, below[0], kDarkSash);
    }
    slab(to, Stuff::base_stone, f, 0, middle - half - 0.05F, kFoot, kPlinth, 0.12F), slab(to, Stuff::base_stone, f, middle + half + 0.05F, wide, kFoot, kPlinth, 0.12F);
    slab(to, Stuff::render_plain, f, 0, wide, 6.3F, 6.75F, 0.3F);
    const Front up = f.moved(0, 6.6F, 0);
    const float side = half * 0.42F;
    const std::array<Hole, 4> holes{{{middle - half, middle - half + side * 0.85F, 0.75F, 3.35F}, {middle - side, middle + side, 0.75F, 3.35F, side * 0.9F}, {middle + half - side * 0.85F, middle + half, 0.75F, 3.35F}, {middle - half, middle + half, 4.75F, 4.75F + half, half}}};
    pierced(to, Stuff::station_brick, Stuff::render_plain, up, wide, kCornice - 6.6F, holes, 0.3F);
    for (const Hole& hole : holes) {
        sash(to, up, hole, {.frame = Stuff::render_plain, .glass = Stuff::station_glass, .columns = hole.right - hole.left > 2 ? 4 : 2, .rows = 3, .back = 0.3F});
    }
    slab(to, Stuff::render_plain, up, middle - half - 0.3F, middle + half + 0.3F, 0.4F, 0.72F, 0.22F);
    slab(to, Stuff::render_plain, up, middle - half - 0.3F, middle + half + 0.3F, 3.4F, 4.72F, 0.14F);
    slab(to, Stuff::render_plain, up, middle - half - 0.4F, middle + half + 0.4F, 4.45F, 4.75F, 0.28F);
    arch_band(to, Stuff::render_plain, up, holes[3], 0.6F, 0.16F, 11);
    for (const float x : {middle - side - 0.16F, middle + side - 0.02F}) {
        slab(to, Stuff::render_plain, up, x, x + 0.18F, 0.75F, 3.35F, 0.12F);
    }
    for (const float x : {0.0F, wide - pier}) {
        slab(to, Stuff::render, f, x, x + pier, 6.75F, kCornice, 0.22F);
        slab(to, Stuff::render_plain, f, x - 0.02F, x + pier + 0.02F, 13.6F, 14.4F, 0.34F);
    }
    slab(to, Stuff::render_plain, f, 0, wide, 14.9F, 15.3F, 0.3F);
    dentils(to, Stuff::render_plain, f, 0.05F, wide - 0.05F, 15.55F, 16.1F, 0.5F, 0.6F);
    // A railing of turned posts over the cornice, between blocks that carry a ball.
    balustrade(to, Stuff::render_plain, f, 0.9F, wide - 0.9F, kCorniceTop, kCorniceTop + 1.25F, -0.35F);
    for (const float x : {0.0F, wide - 1.0F}) {
        box(to, Stuff::render_plain, f, {x, kCorniceTop - 0.1F, -0.9F}, {x + 1.0F, kParapet - 0.45F, 0.1F}, kNoBottom);
        box(to, Stuff::render_plain, f, {x - 0.08F, kParapet - 0.45F, -0.98F}, {x + 1.08F, kParapet - 0.27F, 0.18F});
        turned(to, Stuff::render_plain, f.moved(x + 0.5F, kParapet - 0.27F, -0.4F), {{0.34F, 0}, {0.28F, 0.12F}, {0.46F, 0.34F}, {0.48F, 0.55F}, {0.36F, 0.82F}, {0, 0.98F}}, 18);
    }
}

}  // namespace

Vec3 on_steps(float along, int step) {
    return front_along(kArchLeft, kArchRight, kStationLevel)(along, kFloor * static_cast<float>(step + 1) / kSteps, -0.1F - 0.34F * (static_cast<float>(step) + 0.5F));
}
float steps_face() {
    const Vec3 out = front_along(kArchLeft, kArchRight, kStationLevel).out;
    return std::atan2(-out.x, -out.z);
}

void build_entrance(Solid& to) {
    build_middle(to);
    build_wing(to, in_grid(-38.5, 6.7), in_grid(-42.3, 2.6), 0.45F, true);
    build_wing(to, in_grid(-22.3, 23.2), in_grid(-26.6, 18.9), 0.45F, true);
    build_wing(to, in_grid(-21.5, 31.9), in_grid(-21.6, 23.3), 1.7F, false);
    build_wing(to, in_grid(-42.3, 1.8), in_grid(-51.0, 1.8), 1.7F, false);
    // Where the middle stands before the wings.
    walls(to, Stuff::render, std::array{in_grid(-26.6, 18.9), in_grid(-24.0, 16.0), in_grid(-29, 13)}, kStationLevel + kFoot, kStationLevel + kCornice);
    walls(to, Stuff::render, std::array{in_grid(-35.7, 4.1), in_grid(-38.5, 6.7), in_grid(-33, 9)}, kStationLevel + kFoot, kStationLevel + kCornice);
    for (const auto& [a, b] : {std::array{in_grid(-21.6, 23.3), in_grid(-22.3, 23.2)}, {in_grid(-42.3, 2.6), in_grid(-42.3, 1.8)}}) {
        box(to, Stuff::render, front_along(a, b, kStationLevel), {-0.02F, kFoot, -0.3F}, {static_cast<float>(length(b - a)) + 0.02F, kCornice, 0}, kNoBack);
    }
    const std::array path{in_grid(-31.5, 31.9), in_grid(-21.5, 31.9), in_grid(-21.6, 23.5), in_grid(-26.6, 18.9), in_grid(-24.0, 16.0), in_grid(-35.7, 4.1), in_grid(-38.5, 6.7), in_grid(-42.3, 2.6), in_grid(-42.3, 1.8), in_grid(-51.0, 1.8), in_grid(-51.0, 5)};
    crown(to, path, false);
}

}  // namespace street
