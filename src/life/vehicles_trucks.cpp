// Lorries: rigid ones for the town, no longer than a car park's bay can bear, and articulated ones for the freeway.
#include <array>
#include <cmath>
#include <format>
#include <numbers>

#include "life/vehicle_shape.hpp"

using namespace vehicle_blocks;

void add_cab(Shape& s, const CabPlan& p, std::string_view paint) {
    const double w = p.width, belt = (p.bottom + p.top) / 2, glass_top = p.top - 0.3, front = p.front;
    s.wide(paint, w, p.bottom, belt, p.back, front);
    s.wide(paint, w - 0.02, belt - 0.02, p.top, p.back, front - 0.07);
    s.wide(kGlass, w - 0.16, belt + 0.04, glass_top, front - 0.3, front - 0.05);
    s.wide(kGlass, w + 0.012, belt + 0.06, glass_top - 0.04, front - 1.02, front - 0.3);
    s.wide(kDark, w - 0.7, p.bottom + 0.42, belt - 0.1, front - 0.2, front + 0.015);
    s.wide(kDark, w + 0.02, p.bottom - 0.14, p.bottom + 0.26, front - 0.5, front + 0.05);
    s.wide(kLamp, w - 0.1, p.bottom + 0.05, p.bottom + 0.21, front - 0.1, front + 0.065).wide(kDark, w - 0.98, p.bottom + 0.03, p.bottom + 0.23, front - 0.1, front + 0.08);
    s.wide(kBlack, w - 0.1, glass_top + 0.02, glass_top + 0.09, front - 0.1, front + 0.14);
    s.wide(kBlack, w + 0.46, belt + 0.12, belt + 0.62, front - 0.12, front - 0.03);
}

LampPlan cab_lamps(const CabPlan& p, double back, double back_y) {
    const double half = p.width / 2;
    return {half - 0.48, half - 0.05, p.bottom + 0.05, p.bottom + 0.21, p.front + 0.05, half - 0.42, half - 0.06, back_y, back_y + 0.18, back};
}

namespace {

constexpr std::uint16_t kAnywhere = only(Way::freeway) | only(Way::paved) | only(Way::street) | only(Way::boulevard);
constexpr std::uint16_t kMainRoads = only(Way::freeway) | only(Way::paved) | only(Way::boulevard);
constexpr double kWide = 2.44, kFrame = 0.95, kWheel = 0.96;

// A rigid lorry of seven blocks, its cab at the front and room for a body from kBack to kBodyFront.
constexpr CabPlan kCab{2.36, 0.5, 2.6, 1.85, 3.5};
constexpr double kBack = -3.45, kBodyFront = 1.72;

Shape rigid(const std::string& name, std::string_view paint, std::string_view hub = kSteel) {
    Shape s(name + " " + std::string(paint));
    add_cab(s, kCab, paint);
    s.wide(kDark, 1.3, 0.62, kFrame, kBack, 2.0);
    s.axle(2.45, kWide, kWheel, hub).axle(-1.95, kWide, kWheel, hub);
    s.wide(kDark, kWide - 0.14, 0.6, 0.86, kBack - 0.02, kBack + 0.12);
    s.pair(kTail, 0.8, 1.16, 0.64, 0.82, kBack - 0.035, kBack + 0.1).wide(kWhite, 0.5, 0.67, 0.78, kBack - 0.035, kBack + 0.1);
    return s;
}

VehicleKind rigid_kind(Depot& depot, std::string name, double height, double speed, std::uint16_t ways, std::vector<std::uint16_t> looks) {
    VehicleKind kind{std::move(name), 7.0, kWide + 0.04, height, 4.4, speed, 0, ways, std::move(looks)};
    kind.seats = rows_of_seats(1.32, 2.3, 2.65, 1, 1);
    depot.lamps(kind.shows, cab_lamps(kCab, kBack - 0.03, 0.64));
    depot.steering(kind.shows, 1.05, 2.45, 0.32, kWheel);
    return kind;
}

constexpr double kBeacon = 0.18;
void beacon(Shape& s, double y, double z) { s.box("orange_terracotta", -0.11, 0.11, y, y + kBeacon, z - 0.11, z + 0.11); }
void flash(Depot& depot, VehicleKind& kind, double y, double z) { depot.beacon(kind.shows, 0, y, y + kBeacon, z); }

void box_trucks(Depot& depot) {
    const auto box = [](const std::string& name, std::string_view cab, std::string_view walls, std::string_view stripe) {
        Shape s = rigid(name, cab);
        s.wide(walls, kWide, kFrame - 0.02, 3.25, kBack, kBodyFront);
        s.wide(stripe, kWide + 0.016, 1.6, 2.1, -3.2, 1.5);
        s.wide(kSteel, kWide - 0.2, 1.08, 3.12, kBack - 0.02, kBack + 0.1).wide(kDark, 0.03, 1.08, 3.12, kBack - 0.035, kBack + 0.1);
        return s;
    };
    VehicleKind truck = rigid_kind(depot, "box truck", 3.25, 14, kAnywhere,
                                   {depot.add(box("box truck", "white_concrete", "white_concrete", "light_blue_concrete").done()), depot.add(box("box truck", "blue_concrete", "light_gray_concrete", "blue_concrete").done()),
                                    depot.add(box("box truck", "orange_concrete", "white_concrete", "orange_concrete").done()), depot.add(box("box truck", "gray_concrete", "green_terracotta", "smooth_sandstone").done())});
    Shape open("open box truck");
    open.wide(kBlack, 2.2, 1.05, 3.05, kBack - 0.05, kBack + 0.1).wide("barrel[facing=up]", 0.9, 1.05, 1.95, kBack - 0.07, kBack + 0.1).box("oak_planks", 0.5, 1.05, 1.05, 2.4, kBack - 0.07, kBack + 0.1);
    open.wide(kSteel, 2.3, 0.88, 0.98, kBack - 1.3, kBack - 0.05);  // the lift that takes goods down
    truck.open_doors.assign(truck.looks.size(), depot.add(open.done()));
    depot.kind(std::move(truck));

    // Its cooler sits above the cab.
    const auto cold = [&](std::string_view paint) {
        Shape s = box("refrigerated truck", paint, "smooth_quartz", paint);
        s.wide(kSteel, 1.7, 2.62, 3.2, 1.7, 2.25).wide(kDark, 1.3, 2.75, 3.05, 1.7, 2.265);
        return s.done();
    };
    depot.kind(rigid_kind(depot, "refrigerated truck", 3.25, 14, kAnywhere, depot.painted(cold, {{"white_concrete"}, {"cyan_concrete"}, {"red_concrete"}})));

    const auto flat = [&](std::string_view load, bool tall) {
        Shape s = rigid("flatbed truck", tall ? "red_terracotta" : "green_concrete");
        s.wide("spruce_planks", kWide, kFrame, 1.1, kBack, kBodyFront).wide(kDark, kWide - 0.1, 1.1, 2.0, 1.6, 1.7);
        s.wide(load, 1.9, 1.1, tall ? 2.1 : 1.7, -3.1, -0.9).wide(load, 1.9, 1.1, tall ? 1.9 : 1.7, -0.6, 1.4);
        s.wide("yellow_concrete", 1.93, 1.1, tall ? 2.13 : 1.73, -2.1, -2.02);  // a strap
        return s.done();
    };
    depot.kind(rigid_kind(depot, "flatbed truck", 2.6, 14, kAnywhere, {depot.add(flat("bricks", false)), depot.add(flat("oak_planks", true)), depot.add(flat("smooth_stone", false)), depot.add(flat("hay_block", true))}));
}

void building_trucks(Depot& depot) {
    const auto tipper = [&](std::string_view paint, std::string_view load) {
        Shape s = rigid("tipper", paint);
        s.wide(kSteel, kWide, kFrame, 1.12, kBack, kBodyFront);
        s.pair(paint, 1.08, 1.22, 1.1, 2.1, kBack + 0.02, 1.7).wide(paint, 2.3, 1.1, 2.0, kBack + 0.03, kBack + 0.17).wide(paint, 2.3, 1.1, 2.3, 1.5, 1.68);
        s.wide(paint, 2.3, 2.62, 2.7, 1.6, 2.8);  // the ledge over the cab
        s.wide(paint, kWide + 0.05, 1.98, 2.1, kBack, 1.72);
        if (!load.empty()) {
            s.wide(load, 2.18, 1.1, 1.9, -3.25, 1.5).tipped(load, 0, 1.75, -0.9, 1.5, 0.9, 0.9, 45);
        }
        return s.done();
    };
    depot.kind(rigid_kind(depot, "tipper", 2.7, 13, kAnywhere, {depot.add(tipper("orange_concrete", "coarse_dirt")), depot.add(tipper("yellow_concrete", "stone")), depot.add(tipper("blue_concrete", "")), depot.add(tipper("white_concrete", "sandstone"))}));

    const auto mixer = [&](std::string_view paint) {
        Shape s = rigid("concrete mixer", "white_concrete");
        // The drum lies aslant, thickest in the middle.
        constexpr double kSlant = 14;
        const auto ring = [&](std::string_view block, double along, double diameter, double length) {
            const double a = kSlant * std::numbers::pi / 180, y = 2.15 - along * std::sin(a), z = -0.75 + along * std::cos(a), side = diameter * 0.75;
            s.tipped(block, 0, y, z, side, side, length, kSlant);
            // The second square stands on its corner, so it is a little wider than high.
            s.tipped(block, 0, y, z, diameter, diameter * 0.42, length - 0.03, kSlant).tipped(block, 0, y, z, diameter * 0.42, diameter, length - 0.05, kSlant);
        };
        ring(paint, 0.35, 2.1, 1.7);
        ring("white_concrete", 1.5, 1.5, 0.9);
        ring("white_concrete", -1.2, 1.6, 1.4);
        s.wide(kSteel, 1.0, 2.55, 2.95, -3.2, -2.5).slope(kSteel, 0, 0.5, {-3.9, 1.3}, {-3.0, 2.3}, 0.1);
        s.pair(kDark, 0.75, 0.9, kFrame, 2.2, -2.9, -2.7).wide("light_blue_concrete", 1.5, kFrame, 1.75, 1.25, 1.7);
        return s.done();
    };
    VehicleKind mix = rigid_kind(depot, "concrete mixer", 3.4, 12, kAnywhere, depot.painted(mixer, {{"orange_concrete"}, {"light_blue_concrete"}, {"green_concrete"}}));
    mix.length = 7.3;
    depot.kind(std::move(mix));

    // A telescopic arm that lies over the cab, on a base that turns.
    Shape c("crane truck");
    const CabPlan low{2.4, 0.5, 2.2, 2.6, 4.4};
    add_cab(c, low, "yellow_concrete");
    c.wide("yellow_concrete", 2.4, 0.7, 1.3, -4.4, 2.7).pair(kBlack, 1.0, 1.23, 1.3, 1.36, -4.3, 2.4);
    c.box("yellow_concrete", -1.1, 0.4, 1.3, 2.3, -2.6, -0.2).box(kGlass, -1.12, -0.35, 1.5, 2.2, -0.9, -0.17).box(kDark, -1.1, 1.1, 1.36, 2.2, -4.1, -2.8);
    c.bar("yellow_concrete", 0.62, 0.66, {-3.4, 2.1}, {2.6, 2.75}, 0.62).bar(kWhite, 0.62, 0.5, {2.2, 2.72}, {5.0, 3.0}, 0.44);
    c.box(kDark, 0.42, 0.82, 2.3, 2.9, 4.9, 5.2).box("red_concrete", 0.52, 0.72, 1.95, 2.3, 4.96, 5.14);
    c.wide(kTail, 2.2, 0.78, 0.96, -4.43, -4.3).wide(kDark, 1.3, 0.76, 0.98, -4.445, -4.3);
    beacon(c, 2.2, 3.3);
    c.axle(3.2, kWide, 1.05, "yellow_concrete").axle(-1.2, kWide, 1.05, "yellow_concrete").axle(-2.7, kWide, 1.05, "yellow_concrete");
    VehicleKind crane{"crane truck", 9.4, 2.5, 3.2, 5.2, 10, 0, kMainRoads, {depot.add(c.done())}};
    crane.seats = rows_of_seats(0.95, 2.3, 3.5, 1, 1);
    depot.lamps(crane.shows, cab_lamps(low, -4.43, 0.78));
    flash(depot, crane, 2.2, 3.3);
    depot.kind(std::move(crane));
}

void town_trucks(Depot& depot) {
    const auto rubbish = [&](std::string_view paint) {
        Shape s = rigid("rubbish truck", paint);
        s.wide(kWhite, kWide, kFrame, 3.0, -2.0, kBodyFront).wide(paint, kWide - 0.04, 0.9, 2.95, -3.1, -1.95);
        s.slope(paint, 0, kWide - 0.06, {-3.48, 1.4}, {-2.9, 2.96}, 0.6).wide(kBlack, 2.0, 0.95, 1.55, -3.5, -3.0);
        s.wide("lime_concrete", kWide + 0.015, 1.4, 1.75, -1.9, 1.5).pair("yellow_concrete", 1.14, 1.24, 1.0, 2.7, -3.12, -3.0);
        beacon(s, 2.6, 2.7);
        return s.done();
    };
    VehicleKind bin = rigid_kind(depot, "rubbish truck", 3.0, 11, only(Way::street) | only(Way::boulevard) | only(Way::paved), depot.painted(rubbish, {{"orange_concrete"}, {"green_concrete"}, {"white_concrete"}}));
    flash(depot, bin, 2.6, 2.7);
    Shape tipping("bin being emptied");
    tipping.tipped("green_concrete", 0.45, 1.9, -3.65, 0.6, 1.0, 0.6, 130).tipped("black_concrete", 0.45, 1.5, -3.95, 0.66, 0.08, 0.66, 130);
    bin.open_doors.assign(bin.looks.size(), depot.add(tipping.done()));
    depot.kind(std::move(bin));

    const auto tow = [&](std::string_view paint, bool loaded) {
        Shape s = rigid("tow truck", paint);
        s.slope(kSteel, 0, kWide, {-3.55, 0.98}, {1.6, 1.2}, 0.14).wide(paint, 2.2, 1.1, 1.9, 1.45, 1.7);
        beacon(s, 2.6, 2.7);
        if (loaded) {
            // A broken-down car, in a few strokes.
            s.wide("light_blue_concrete", 1.8, 1.42, 2.05, -3.4, 0.8).wide("light_blue_concrete", 1.56, 2.0, 2.6, -2.5, -0.5).wide(kGlass, 1.6, 2.1, 2.52, -2.35, -0.65);
            s.slope(kGlass, 0, 1.5, {-0.55, 2.58}, {0.1, 2.05}, 0.3).slope(kGlass, 0, 1.5, {-3.0, 2.05}, {-2.45, 2.58}, 0.3);
            s.tipped(kTyre, 0, 1.45, -2.6, 1.84, 0.5, 0.5, 0).tipped(kTyre, 0, 1.52, 0.0, 1.84, 0.5, 0.5, 0);
        }
        return s.done();
    };
    VehicleKind rescue = rigid_kind(depot, "tow truck", 2.78, 13, kAnywhere, {depot.add(tow("yellow_concrete", true)), depot.add(tow("yellow_concrete", false)), depot.add(tow("red_concrete", false))});
    flash(depot, rescue, 2.6, 2.7);
    depot.kind(std::move(rescue));

    const auto tank = [&](std::string_view paint) {
        Shape s = rigid("tank truck", "white_concrete");
        s.tube(kBright, 0, 2.05, -0.85, 2.1, 5.1).tube(paint, 0, 2.05, -0.85, 2.16, 0.7);
        s.wide(kDark, 0.6, 2.98, 3.16, -2.4, 0.8).pair(kDark, 0.55, 0.7, kFrame, 1.4, -3.2, 1.4);
        return s.done();
    };
    depot.kind(rigid_kind(depot, "tank truck", 3.16, 13, kAnywhere, depot.painted(tank, {{"blue_concrete"}, {"red_concrete"}, {"green_concrete"}})));

    // Brushes turn at its front corners.
    const CabPlan small{1.9, 0.42, 2.2, 0.9, 2.2};
    Shape w("street sweeper");
    add_cab(w, small, "white_concrete");
    w.wide("orange_concrete", 1.9, 0.5, 2.1, -2.1, 0.88).wide(kSteel, 1.92, 0.7, 0.95, -2.0, 0.8).wide(kGlass, 0.7, 1.4, 1.9, -2.115, -2.0);
    w.post("yellow_terracotta", 0.85, 1.9, 0.75, 0.02, 0.2).post("yellow_terracotta", -0.85, 1.9, 0.75, 0.02, 0.2);
    w.wide(kTail, 1.7, 0.98, 1.12, -2.12, -2.0).wide("orange_concrete", 0.9, 0.96, 1.14, -2.135, -2.0);
    beacon(w, 2.2, 1.5);
    w.axle(1.2, 1.94, 0.7).axle(-1.3, 1.94, 0.7);
    VehicleKind sweeper{"street sweeper", 4.6, 2.3, 2.38, 2.5, 5, 0, only(Way::street) | only(Way::boulevard), {depot.add(w.done())}};
    sweeper.seats = rows_of_seats(0.95, 1.8, 1.5, 1, 1);
    LampPlan lamps = cab_lamps(small, -2.12, 0.98);
    lamps.back_x0 = 0.47, lamps.back_x1 = 0.84, lamps.back_y1 = 1.12;
    depot.lamps(sweeper.shows, lamps);
    flash(depot, sweeper, 2.2, 1.5);
    depot.kind(std::move(sweeper));
}

// ---- Articulated lorries ----

constexpr CabPlan kTallCab{2.44, 0.52, 3.15, 0.35, 2.4};
constexpr double kTrailer = 8.6, kEnd = kTrailer / 2;

Model tractor_unit(std::string_view paint) {
    Shape s(std::format("lorry {}", paint));
    add_cab(s, kTallCab, paint);
    s.wide(kDark, 1.3, 0.6, 0.9, -2.3, 0.5).wide(kDark, 1.0, 0.9, 1.02, -1.9, -0.8);
    s.slope(paint, 0, 2.2, {0.42, 3.62}, {1.7, 3.12}, 0.4).pair(kSteel, 0.7, 1.2, 0.5, 0.95, -0.5, 0.4);
    s.wide(kTail, 2.2, 0.66, 0.82, -2.36, -2.24).wide(kDark, 1.5, 0.64, 0.84, -2.375, -2.24);
    s.axle(1.45, 2.48, 1.0, kBright).axle(-1.35, 2.48, 1.0, kBright);
    return s.done();
}

// Everything a trailer has besides its load.
Shape trailer(const std::string& name, double floor) {
    Shape s(name);
    s.wide(kDark, 1.5, floor - 0.26, floor, -kEnd + 0.05, kEnd - 0.1);
    s.axle(-3.2, 2.48, 0.98).axle(-2.1, 2.48, 0.98);
    s.wide(kDark, 2.36, 0.55, 0.82, -kEnd - 0.02, -kEnd + 0.1).pair(kTail, 0.76, 1.12, 0.6, 0.78, -kEnd - 0.035, -kEnd + 0.1);
    s.pair(kDark, 0.55, 0.7, 0.1, floor - 0.2, 1.9, 2.05);  // the legs it rests on alone
    return s;
}

LampPlan trailer_lamps() { return {0.76, 1.12, 0.6, 0.78, kEnd, 0.76, 1.12, 0.6, 0.78, -kEnd - 0.03}; }

Model box_trailer(std::string_view cover, std::string_view sign) {
    Shape s = trailer(std::format("trailer {}", cover), 1.1);
    s.wide(cover, 2.5, 1.08, 3.65, -kEnd, kEnd);
    s.wide(sign, 2.516, 1.75, 2.75, -2.6, 2.6).wide(kSteel, 2.516, 1.08, 1.2, -kEnd + 0.03, kEnd - 0.03);
    s.wide(kSteel, 2.3, 1.2, 3.55, -kEnd - 0.015, -kEnd + 0.1).wide(kDark, 0.03, 1.2, 3.55, -kEnd - 0.03, -kEnd + 0.1);
    return s.done();
}

Model container_trailer(std::string_view paint) {
    Shape s = trailer(std::format("container trailer {}", paint), 1.1);
    s.wide(paint, 2.42, 1.12, 3.6, -kEnd + 0.05, kEnd - 0.2);
    for (int i = 0; i < 5; ++i) {
        const double z = -3.6 + i * 1.75;
        s.wide(paint, 2.5, 1.2, 3.52, z, z + 0.5);  // the folds of its walls
    }
    s.wide(kDark, 0.04, 1.2, 3.5, -kEnd + 0.03, -kEnd + 0.1).pair(kSteel, 0.4, 0.45, 1.2, 3.5, -kEnd + 0.02, -kEnd + 0.1);
    return s.done();
}

Model tank_trailer(std::string_view paint) {
    Shape s = trailer(std::format("tank trailer {}", paint), 1.05);
    s.tube(kBright, 0, 2.2, 0, 2.36, 8.4);
    for (const double z : {-3.0, 3.0}) {
        s.tube(paint, 0, 2.2, z, 2.42, 0.45);
    }
    s.wide(kDark, 0.6, 3.3, 3.42, -3.2, 3.2).pair(kDark, 0.62, 0.8, 1.0, 1.5, -3.9, 3.9);
    s.wide("orange_concrete", 0.5, 1.7, 2.0, -4.235, -4.1);
    return s.done();
}

Model log_trailer() {
    Shape s = trailer("logging trailer", 1.1);
    constexpr std::string_view kLog = "spruce_log[axis=z]";
    for (const double x : {-0.76, 0.0, 0.76}) {
        s.box(kLog, x - 0.36, x + 0.36, 1.12, 1.84, -kEnd + 0.1 + x * 0.2, kEnd - 0.4 + x * 0.3);
    }
    for (const double x : {-0.4, 0.38}) {
        s.box(kLog, x - 0.35, x + 0.35, 1.84, 2.54, -kEnd + 0.2 + x * 0.3, kEnd - 0.6 + x * 0.2);
    }
    s.box(kLog, -0.36, 0.33, 2.54, 3.2, -kEnd + 0.3, kEnd - 0.9);
    for (const double z : {-3.2, 0.0, 3.2}) {
        s.pair(kDark, 1.16, 1.25, 1.0, 3.0, z, z + 0.12);
    }
    return s.done();
}

// Two decks with cars on them, each in a few strokes.
Model car_transporter(int mix) {
    Shape s = trailer("car transporter", 0.95);
    s.wide(kSteel, 2.4, 0.93, 1.02, -kEnd, kEnd).wide(kSteel, 2.4, 2.42, 2.52, -kEnd, kEnd);
    for (const double z : {-kEnd + 0.05, -0.05, kEnd - 0.15}) {
        s.pair(kBlack, 1.14, 1.24, 0.95, 2.6, z, z + 0.1);
    }
    constexpr std::array<std::string_view, 6> kPaints{"red_concrete", "white_concrete", "blue_concrete", "clay", "yellow_concrete", "gray_concrete"};
    for (int i = 0; i < 4; ++i) {
        const double y = i < 2 ? 1.02 : 2.52, z = i % 2 == 0 ? -2.1 : 2.15;
        const std::string_view paint = kPaints[static_cast<std::size_t>(i * 2 + mix) % kPaints.size()];
        s.wide(kTyre, 1.8, y, y + 0.4, z - 1.5, z - 0.95).wide(kTyre, 1.8, y, y + 0.4, z + 0.95, z + 1.5);
        s.wide(paint, 1.78, y + 0.2, y + 0.75, z - 1.95, z + 1.95).wide(kGlass, 1.6, y + 0.75, y + 1.22, z - 1.3, z + 0.7).wide(paint, 1.62, y + 1.2, y + 1.28, z - 1.1, z + 0.4);
    }
    return s.done();
}

Model tipping_trailer(std::string_view paint) {
    Shape s = trailer(std::format("tipping trailer {}", paint), 1.1);
    s.wide(paint, 2.46, 1.1, 2.7, -kEnd, kEnd - 0.1).wide("gravel", 2.2, 2.4, 2.78, -kEnd + 0.15, kEnd - 0.25).tipped("gravel", 0, 2.6, -1.5, 1.6, 0.8, 0.8, 45).tipped("gravel", 0, 2.6, 1.7, 1.6, 0.8, 0.8, 45);
    s.wide(kDark, 2.5, 2.6, 2.72, -kEnd + 0.02, kEnd - 0.12);
    for (int i = 0; i < 4; ++i) {
        s.wide(kDark, 2.49, 1.15, 2.62, -3.4 + i * 2.2, -3.28 + i * 2.2);
    }
    return s.done();
}

void articulated(Depot& depot) {
    VehicleKind lorry{"lorry", 4.8, 2.52, 3.65, 2.8, 14, 0, only(Way::freeway), depot.painted(tractor_unit, {{"blue_concrete", 2}, {"white_concrete", 3}, {"red_concrete", 2}, {"green_concrete", 1}, {"gray_concrete", 1}})};
    lorry.trailer_length = kTrailer;
    lorry.seats = rows_of_seats(1.5, 2.4, 1.5, 1, 1);
    depot.lamps(lorry.shows, cab_lamps(kTallCab, -2.36, 0.66));
    depot.steering(lorry.shows, 1.07, 1.45, 0.32, 1.0);
    depot.rear_lamps(lorry.trailer_shows, trailer_lamps());
    const auto with = [&](std::string name, std::vector<std::uint16_t> trailers) {
        VehicleKind kind = lorry;
        kind.name = std::move(name);
        kind.trailer_looks = std::move(trailers);
        depot.kind(std::move(kind));
    };
    with("lorry", {depot.add(box_trailer("white_concrete", "blue_concrete")), depot.add(box_trailer("light_gray_concrete", "orange_concrete")), depot.add(box_trailer("green_terracotta", "white_concrete")), depot.add(box_trailer("red_concrete", "smooth_sandstone")), depot.add(box_trailer("yellow_concrete", "gray_concrete"))});
    with("container lorry", {depot.add(container_trailer("blue_terracotta")), depot.add(container_trailer("orange_terracotta")), depot.add(container_trailer("green_concrete")), depot.add(container_trailer("light_gray_concrete"))});
    with("tanker", {depot.add(tank_trailer("orange_concrete")), depot.add(tank_trailer("blue_concrete"))});
    with("logging truck", {depot.add(log_trailer())});
    with("car transporter", {depot.add(car_transporter(0)), depot.add(car_transporter(1))});
    with("tipping lorry", {depot.add(tipping_trailer("cyan_concrete")), depot.add(tipping_trailer("red_terracotta"))});
}

}  // namespace

void add_trucks(Depot& depot) {
    box_trucks(depot);
    building_trucks(depot);
    town_trucks(depot);
    articulated(depot);
}
