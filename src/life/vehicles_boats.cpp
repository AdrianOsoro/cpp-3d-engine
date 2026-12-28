// Boats and ships. A model's own place is at the water's surface.
#include <algorithm>
#include <array>
#include <format>

#include "core/noise.hpp"
#include "life/vehicle_shape.hpp"

using namespace vehicle_blocks;

namespace {

constexpr std::uint16_t kSea = only(Way::sea);

// The sides of a hull meet in a point at the bow, a little higher than the rest, and reach below the water.
Shape hull(std::string name, std::string_view planks, double length, double width, double side) {
    Shape s(std::move(name));
    const double h = length / 2, shoulder = h * 0.35, thick = width * 0.12;
    s.wide(planks, width, -0.6, side, -h, shoulder);
    for (const int left : {-1, 1}) {
        s.plank(planks, left * (width - thick) / 2, shoulder - thick / 2, 0, h - thick / 2, -0.6, side + 0.22, thick);
    }
    // The foredeck, in pieces that stay within the sides.
    constexpr int kPieces = 3;
    for (int i = 0; i < kPieces; ++i) {
        const double z0 = lerp(shoulder, h, i / (kPieces + 0.5)), z1 = lerp(shoulder, h, (i + 1) / (kPieces + 0.5));
        s.wide(planks, width * (h - z1) / (h - shoulder), -0.55, side - 0.02 * (i + 1), z0, z1);
    }
    return s;
}

Model sailing_boat(std::string_view sail) {
    constexpr std::string_view kMast = "stripped_spruce_wood";
    Shape s = hull(std::format("sailing boat {}", sail), "white_concrete", 8, 2.6, 0.7);
    s.wide("oak_planks", 2.2, 0.7, 0.78, -3.8, 1.4).wide(kMast, 1.5, 0.78, 1.2, -1.0, 1.2);
    s.box(kMast, -0.09, 0.09, 0.7, 10.2, 0.6, 0.78).box(kMast, -0.07, 0.07, 1.75, 1.89, -3.4, 0.6);
    // Strips that get shorter towards the top; their edges are seen as steps, so there are many.
    const auto strips = [&](std::string_view cloth, int count, double low, double high, double mast, double foot, double thick) {
        for (int i = 0; i < count; ++i) {
            const double end = lerp(foot, mast, (i + 0.35) / count);
            s.box(cloth, -thick, thick, lerp(low, high, static_cast<double>(i) / count), lerp(low, high, (i + 1.0) / count), std::min(mast, end), std::max(mast, end));
        }
    };
    strips(sail, 9, 1.89, 10.0, 0.6, -3.35, 0.03);
    strips("white_wool", 7, 1.5, 7.6, 0.8, 3.5, 0.02);
    return s.done();
}

Model fishing_boat(std::string_view paint) {
    return hull(std::format("fishing boat {}", paint), paint, 10, 3.2, 1.0)
        .wide("white_concrete", 3.24, 0.7, 0.85, -5, 2)
        .wide("oak_planks", 2.8, 1.0, 1.08, -4.8, 2)
        .wide("white_concrete", 2.2, 1.08, 3.0, 0.2, 2.2).wide(kGlass, 2.26, 2.0, 2.7, 0.5, 2.26)
        .wide(paint, 2.5, 3.0, 3.15, 0, 2.5)
        .box("iron_block", -0.08, 0.08, 1.0, 5.6, -0.5, -0.34).tipped("iron_block", 0, 3.6, -2.2, 0.1, 0.1, 4.2, -35 + 70)
        .box("orange_concrete", 0.5, 1.2, 1.08, 1.7, -3.6, -2.4).box("barrel[facing=up]", -1.2, -0.4, 1.08, 1.9, -4.4, -3.6)
        .done();
}

Model freighter() {
    Shape s = hull("freighter", "red_terracotta", 30, 7, 2.2);
    s.wide("gray_concrete", 7.06, 1.4, 2.3, -15, 6).wide("white_concrete", 5.6, 2.3, 7.4, -14, -10).wide(kGlass, 5.66, 5.8, 6.7, -13.6, -9.94)
        .wide("white_concrete", 7.2, 7.4, 7.7, -14.2, -9.8).wide("orange_concrete", 1.6, 7.7, 10, -13, -11.4);
    const std::array<std::string_view, 6> boxes{"blue_concrete", "orange_concrete", "green_concrete", "light_gray_concrete", "red_concrete", "cyan_concrete"};
    for (int row = 0; row < 4; ++row) {
        for (int side = 0; side < 2; ++side) {
            const double z = -9.2 + row * 4.4, x = side == 0 ? 0.1 : -3.0;
            const auto pick = static_cast<std::size_t>(row * 2 + side);
            s.box(boxes[pick % 6], x, x + 2.9, 2.3, 4.8, z, z + 4.2);
            if (pick % 3 != 1) {
                s.box(boxes[(pick + 2) % 6], x, x + 2.9, 4.82, 7.2, z, z + 4.2);
            }
        }
    }
    return s.done();
}


Model motor_yacht(std::string_view stripe) {
    return hull(std::format("motor yacht {}", stripe), "white_concrete", 16, 4.4, 1.3)
        .wide(stripe, 4.44, 0.75, 0.95, -8, 2.7)
        .wide("birch_planks", 3.9, 1.3, 1.38, -7.8, 2.8)
        .wide("white_concrete", 3.3, 1.38, 2.7, -4.2, 2.6).wide(kGlass, 3.34, 1.75, 2.35, -3.8, 2.2)
        .slope("white_concrete", 0, 3.28, {2.4, 2.7}, {4.6, 1.4}, 0.8).slope(kGlass, 0, 2.9, {2.4, 2.7}, {4.6, 1.4}, 0.2, 0.03, 0.25)
        .wide("white_concrete", 3.8, 2.7, 2.84, -6.2, 2.7)
        .wide("white_concrete", 2.5, 2.84, 3.9, -2.6, 0.9).wide(kGlass, 2.54, 3.1, 3.65, -2.2, 0.7)
        .slope(kGlass, 0, 2.4, {0.8, 3.9}, {1.9, 2.84}, 0.5).wide("white_concrete", 2.9, 3.9, 4.02, -3.6, 1.1)
        .bar("white_concrete", 0, 1.6, {-2.9, 4.9}, {-2.2, 4.0}, 0.14).box(kSteel, -0.05, 0.05, 4.8, 6.2, -2.9, -2.8)
        .pair("birch_planks", 0.5, 1.6, 1.38, 1.75, -6.6, -5.6).wide(stripe, 2.6, 1.38, 1.85, -5.1, -4.5)
        .pair(kSteel, 1.9, 1.96, 1.85, 1.92, -7.8, 2.6)
        .done();
}

Model speedboat(std::string_view paint) {
    return hull(std::format("speedboat {}", paint), paint, 6, 2.1, 0.62)
        .wide("white_concrete", 2.12, 0.28, 0.4, -3, 1)
        .wide("white_terracotta", 1.6, 0.6, 0.68, -2.4, 0.9)
        .wide("white_wool", 1.5, 0.68, 0.98, -2.2, -1.5).wide("white_wool", 1.4, 0.68, 0.98, -0.7, -0.1).wide("white_wool", 1.4, 0.9, 1.4, -0.82, -0.7)
        .wide(paint, 1.5, 0.66, 1.05, 0.5, 1.0).slope(kClear, 0, 1.6, {0.55, 1.55}, {1.15, 0.9}, 0.04)
        .wide(kBlack, 0.5, 0.2, 1.15, -3.35, -2.95).wide(paint, 0.52, 0.85, 1.05, -3.37, -2.97)
        .pair(kSteel, 0.92, 0.98, 0.62, 1.7, -1.4, -1.34).wide(kSteel, 1.96, 1.7, 1.76, -1.4, -1.34)
        .done();
}

Model rowing_boat(std::string_view paint) {
    return hull(std::format("rowing boat {}", paint), paint, 4, 1.4, 0.42)
        .wide("oak_planks", 1.1, 0.42, 0.46, -1.8, 0.6)
        .wide("spruce_planks", 1.38, 0.5, 0.58, -0.6, -0.25).wide("spruce_planks", 1.3, 0.5, 0.58, -1.7, -1.35)
        .leaning("stripped_oak_wood", 1.35, 0.5, 0.0, 1.9, 0.07, 0.07, -18).leaning("stripped_oak_wood", -1.35, 0.5, 0.0, 1.9, 0.07, 0.07, 18)
        .leaning("stripped_oak_wood", 2.3, 0.19, 0.0, 0.5, 0.05, 0.2, -18).leaning("stripped_oak_wood", -2.3, 0.19, 0.0, 0.5, 0.05, 0.2, 18)
        .done();
}

Model tug(std::string_view paint) {
    return hull(std::format("tug {}", paint), "black_concrete", 13, 4.6, 1.5)
        .wide(paint, 4.64, 0.1, 0.5, -6.5, 2.2).wide("oak_planks", 4.1, 1.5, 1.58, -6.3, 2.2)
        .wide("coal_block", 4.9, 1.15, 1.45, -6.6, 1.4)
        .wide(paint, 3.0, 1.58, 2.9, -2.0, 2.2).pair(kGlass, 1.42, 1.52, 2.0, 2.5, -1.4, -0.8).pair(kGlass, 1.42, 1.52, 2.0, 2.5, 0.2, 0.8)
        .wide("white_concrete", 2.4, 2.9, 4.5, -0.6, 1.8).wide(kGlass, 2.44, 3.5, 4.15, -0.3, 1.84).wide(paint, 2.7, 4.5, 4.65, -0.8, 2.1)
        .post(paint, 0, -1.4, 0.9, 2.9, 4.9).post("black_concrete", 0, -1.4, 0.92, 4.5, 4.95)
        .box(kSteel, -0.06, 0.06, 4.65, 7.2, 0.3, 0.42).wide(kSteel, 1.4, 6.2, 6.3, 0.3, 0.42)
        .wide(kSteel, 1.0, 1.58, 2.3, -4.0, -3.2).wide(kTyre, 1.2, 1.7, 2.1, -3.9, -3.3).tube("coal_block", 0, 1.2, 6.3, 0.9, 0.5)
        .done();
}

Model patrol_boat() {
    return hull("patrol boat", "light_gray_concrete", 14, 3.8, 1.3)
        .wide("blue_concrete", 3.84, 0.7, 0.95, -7, -1.0).wide("orange_concrete", 3.85, 0.7, 0.95, -0.9, -0.3)
        .wide(kDark, 3.4, 1.3, 1.36, -6.8, 2.3)
        .wide("white_concrete", 2.6, 1.36, 3.2, -2.2, 1.4).wide(kGlass, 2.64, 2.3, 2.9, -1.8, 1.1).slope("white_concrete", 0, 2.58, {1.3, 3.2}, {2.4, 1.4}, 0.7).slope(kGlass, 0, 2.3, {1.3, 3.2}, {1.85, 2.3}, 0.2, 0.03, 0.1)
        .wide("white_concrete", 3.0, 3.2, 3.32, -2.5, 1.7).wide("blue_concrete", 1.5, 3.32, 3.5, 0.6, 0.9)
        .pair(kSteel, 0.6, 0.7, 3.3, 4.9, -1.6, -1.5).wide(kSteel, 1.4, 4.8, 4.9, -1.6, -1.5).wide("white_concrete", 1.1, 4.9, 5.05, -1.7, -1.4)
        .wide("orange_concrete", 1.7, 1.4, 1.8, -5.8, -3.6).wide(kSteel, 0.5, 1.36, 2.0, 3.0, 3.5)
        .done();
}

// Rows of benches under a long roof.
Model sightseeing_boat(std::string_view paint) {
    Shape s = hull(std::format("sightseeing boat {}", paint), "white_concrete", 18, 4.2, 1.1);
    s.wide(paint, 4.24, 0.5, 0.8, -9, 3.0).wide("spruce_planks", 3.8, 1.1, 1.16, -8.8, 3.0).wide(paint, 4.0, 3.0, 3.16, -7.2, 1.2).wide("white_concrete", 3.0, 1.16, 3.2, 1.0, 2.8).wide(kGlass, 3.04, 2.1, 2.85, 1.3, 2.84);
    for (int i = 0; i < 5; ++i) {
        const double z = -6.6 + i * 1.5;
        s.wide("oak_planks", 3.2, 1.45, 1.56, z, z + 0.45).wide("oak_planks", 3.2, 1.56, 1.98, z - 0.08, z);
        s.pair(kSteel, 1.86, 1.94, 1.1, 3.0, z + 0.6, z + 0.68);
    }
    s.pair("white_concrete", 1.9, 1.98, 1.16, 1.7, -8.0, 1.0).wide(kSteel, 0.1, 3.2, 4.8, 1.8, 1.9).wide("red_wool", 0.04, 1.9, 2.7, -8.95, -7.9);
    return s.done();
}

Model barge(std::string_view load) {
    Shape s = hull(std::format("barge {}", load), "gray_terracotta", 28, 6, 1.2);
    s.wide("black_concrete", 6.04, 0.95, 1.15, -14, 4).wide(kDark, 5.0, 1.2, 1.75, -8.5, 6.5).wide(load, 4.6, 1.7, 2.1, -8.2, 6.2);
    for (int i = 0; i < 3; ++i) {
        s.tipped(load, 0, 1.95, -5.6 + i * 4.4, 3.6, 1.6, 1.6, 45);
    }
    s.wide("white_concrete", 4.4, 1.2, 3.4, -13, -9.6).wide(kGlass, 4.44, 2.3, 3.0, -12.6, -9.56).wide("cyan_terracotta", 4.8, 3.4, 3.55, -13.2, -9.3).box(kSteel, -0.05, 0.05, 3.5, 5.6, -10.2, -10.1);
    s.wide(kSteel, 1.2, 1.2, 1.8, 9.0, 9.8);
    return s.done();
}

Model tank_ship() {
    Shape s = hull("tank ship", "green_terracotta", 31, 7, 1.9);
    s.wide("red_terracotta", 7.04, -0.1, 0.3, -15.5, 5.4).wide("brown_terracotta", 6.6, 1.9, 1.98, -15.3, 5.4);
    s.wide("white_concrete", 5.6, 1.98, 6.4, -14.6, -10.8).wide(kGlass, 5.64, 5.0, 5.8, -14.2, -10.76).wide("white_concrete", 7.2, 6.4, 6.6, -14.4, -11.4).wide("orange_concrete", 1.6, 6.6, 8.6, -14.2, -12.8).wide("black_concrete", 1.64, 8.1, 8.62, -14.22, -12.78);
    for (int i = 0; i < 4; ++i) {
        s.wide("light_gray_concrete", 4.6, 1.98, 2.7, -9.6 + i * 3.6, -6.8 + i * 3.6);
    }
    s.pair(kSteel, 0.3, 0.5, 2.75, 2.95, -10.4, 6).wide(kSteel, 5.4, 2.8, 3.0, -1.3, -0.9).box("white_concrete", -0.1, 0.1, 1.98, 6.5, -2.4, -2.2).bar("white_concrete", 0, 0.16, {-2.3, 6.3}, {1.2, 4.0}, 0.16);
    s.pair("orange_concrete", 2.85, 3.4, 3.2, 3.9, -13.8, -12.2).wide(kSteel, 1.6, 2.3, 2.9, 10.5, 11.3);
    return s.done();
}

}  // namespace

void add_boats(Depot& depot) {
    const auto add = [&](std::string name, double length, double width, double height, double speed, std::vector<std::uint16_t> looks, std::vector<VehicleSeat> seats) {
        VehicleKind kind{std::move(name), length, width, height, length / 2, speed, 0, kSea, std::move(looks)};
        kind.seats = std::move(seats);
        depot.kind(std::move(kind));
    };
    add("sailing boat", 8, 2.6, 10.2, 3, depot.painted(sailing_boat, {{"white_wool", 3}, {"red_wool"}, {"light_blue_wool"}}), {{0, 0.95, -2.6}, {0.8, 0.95, -2.0}, {-0.8, 0.95, -2.0}});
    add("fishing boat", 10, 3.2, 5.6, 3, depot.painted(fishing_boat, {{"blue_concrete"}, {"green_concrete"}, {"red_concrete"}}), {{0, 1.5, 1.2}, {0.9, 1.3, -1.4}});
    add("freighter", 30, 7.2, 10, 3.5, {depot.add(freighter())}, {{0, 5.9, -12}});
    add("motor yacht", 16, 4.4, 6.2, 5, depot.painted(motor_yacht, {{"blue_concrete"}, {"gray_concrete"}, {"red_concrete"}}), {{0, 3.0, 0}, {1.0, 1.75, -6.1}, {-1.0, 1.75, -6.1}, {0, 1.85, -4.8}});
    add("speedboat", 6.8, 2.1, 1.8, 9, depot.painted(speedboat, {{"red_concrete"}, {"yellow_concrete"}, {"light_blue_concrete"}, {"black_concrete"}}), {{0.35, 0.98, -0.4}, {-0.35, 0.98, -0.4}, {0.4, 0.98, -1.85}, {-0.4, 0.98, -1.85}});
    {
        VehicleKind boat{"rowing boat", 4, 1.5, 1.7, 2, 1.4, 0, kSea, depot.painted(rowing_boat, {{"spruce_planks", 2}, {"green_terracotta"}, {"red_terracotta"}})};
        boat.seats = {{0, 0.58, -0.42}, {0, 0.58, -1.5}};
        depot.kind(std::move(boat));
    }
    add("tug", 13.2, 4.9, 7.2, 3.5, depot.painted(tug, {{"red_concrete"}, {"orange_concrete"}}), {{0, 3.1, 0.8}});
    add("patrol boat", 14, 3.85, 5.05, 7, {depot.add(patrol_boat())}, {{0.5, 1.9, 0.6}, {-0.5, 1.9, 0.6}});
    std::vector<VehicleSeat> benches{{0, 1.9, 2.0}};
    for (int row = 4; row >= 0; --row) {
        for (const double x : {1.2, 0.4, -0.4, -1.2}) {
            benches.push_back({x, 1.56, -6.4 + row * 1.5});
        }
    }
    add("sightseeing boat", 18, 4.24, 4.8, 3.5, depot.painted(sightseeing_boat, {{"blue_concrete"}, {"red_concrete"}}), std::move(benches));
    add("barge", 28, 6.04, 5.6, 2.2, depot.painted(barge, {{"coal_block"}, {"sand"}, {"gravel"}}), {{0, 2.0, -10.6}});
    add("tank ship", 31, 7.2, 8.62, 3, {depot.add(tank_ship())}, {{0, 5.0, -12}});
}
