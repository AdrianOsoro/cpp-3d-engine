// Machines for building sites and farms. Those without roads of their own stand or work where another part of the
// simulation puts them.
#include <format>

#include "life/vehicle_shape.hpp"

using namespace vehicle_blocks;

namespace {

constexpr std::uint16_t kNowhere = 0;
constexpr std::uint16_t kCountry = only(Way::paved) | only(Way::dirt);
constexpr std::string_view kYellow = "yellow_concrete";

// A belt of steel plates round its wheels, at both sides.
void tracks(Shape& s, double x0, double x1, double height, double half) {
    const double end = height * 0.72;
    s.pair(kTyre, x0, x1, 0.02, height, -half + height / 2, half - height / 2);
    for (const double z : {-half + height / 2, half - height / 2}) {
        s.wide(kDark, 2 * x1 + 0.03, 0.18, height - 0.16, z - 0.12, z + 0.12);
        s.tipped(kTyre, (x0 + x1) / 2, height / 2, z, x1 - x0 - 0.02, end, end, 45).tipped(kTyre, -(x0 + x1) / 2, height / 2, z, x1 - x0 - 0.02, end, end, 45);
    }
}

// A cabin one can see from all sides: posts, glass and a roof.
void cabin(Shape& s, double x, double width, double y0, double y1, double z0, double z1, std::string_view paint) {
    s.box(kGlass, x - width / 2 + 0.04, x + width / 2 - 0.04, y0, y1 - 0.1, z0 + 0.04, z1 - 0.04).box(paint, x - width / 2 - 0.04, x + width / 2 + 0.04, y1 - 0.12, y1, z0 - 0.06, z1 + 0.1);
    s.box(paint, x - width / 2, x + width / 2, y0 - 0.02, y0 + 0.3, z0, z1).box(paint, x - width / 2, x + width / 2, y0, y1 - 0.05, z0 + (z1 - z0) * 0.32, z0 + (z1 - z0) * 0.32 + 0.09);
}

void works_lamps(Depot& depot, VehicleKind& kind, double x, double y, double front, double back_y, double back, double beacon_x, double beacon_y, double beacon_z) {
    depot.lamps(kind.shows, {x - 0.22, x, y, y + 0.16, front, x - 0.22, x, back_y, back_y + 0.14, back});
    depot.beacon(kind.shows, beacon_x, beacon_y, beacon_y + 0.18, beacon_z);
}
void beacon(Shape& s, double x, double y, double z) { s.box("orange_terracotta", x - 0.11, x + 0.11, y, y + 0.18, z - 0.11, z + 0.11); }

void diggers(Depot& depot) {
    const auto excavator = [](std::string_view paint, bool reaching) {
        Shape s(std::format("excavator {}{}", paint, reaching ? ", reaching" : ""));
        tracks(s, 0.72, 1.24, 0.82, 1.75);
        s.wide(kDark, 1.5, 0.3, 0.95, -0.9, 0.9);
        s.wide(paint, 2.3, 0.95, 1.5, -1.9, 0.75).wide(paint, 2.3, 1.45, 2.0, -1.95, -0.55).wide(kDark, 2.32, 1.1, 1.7, -1.8, -1.5);
        cabin(s, 0.68, 0.98, 1.42, 2.78, -0.45, 0.95, paint);
        // The boom, the stick and the bucket.
        const Shape::Line root{0.5, 1.4}, elbow = reaching ? Shape::Line{3.0, 3.1} : Shape::Line{1.9, 3.3}, hand = reaching ? Shape::Line{4.9, 1.1} : Shape::Line{3.1, 1.5};
        s.bar(paint, -0.25, 0.42, root, elbow, 0.45).bar(paint, -0.25, 0.34, elbow, hand, 0.34);
        s.bar(kBright, -0.25, 0.14, {root.z + 0.55, root.y}, {(root.z + elbow.z) / 2 + 0.2, (root.y + elbow.y) / 2 + 0.1}, 0.14);
        s.box(kDark, -0.72, 0.22, hand.y - 0.75, hand.y - 0.05, hand.z - 0.55, hand.z + 0.1).tipped(kDark, -0.25, hand.y - 0.62, hand.z - 0.62, 0.92, 0.5, 0.3, 30);
        s.box(kLamp, 0.4, 0.95, 2.62, 2.74, 1.0, 1.1);
        return s.done();
    };
    // Its arm folded, or stretched out to dig.
    for (const bool reaching : {false, true}) {
        VehicleKind digger{reaching ? "excavator at work" : "excavator", reaching ? 7.0 : 5.2, 2.5, 3.6, 2.0, 1.5, 0, kNowhere, {depot.add(excavator(kYellow, reaching)), depot.add(excavator("orange_concrete", reaching))}};
        digger.middle = reaching ? 1.54 : 0.65;
        digger.seats = {{0.68, 1.5, 0.2}};
        depot.kind(std::move(digger));
    }

    // Small wheels in front, a shovel there and a digging arm behind.
    Shape b("backhoe loader");
    b.wide(kYellow, 1.0, 0.75, 1.5, 0.35, 2.0).wide(kDark, 1.02, 0.85, 1.3, 1.6, 2.015).wide(kDark, 1.2, 0.5, 0.85, -1.4, 1.8);
    cabin(b, 0, 1.5, 1.0, 2.75, -1.1, 0.4, kYellow);
    b.pair(kYellow, 0.62, 0.78, 0.7, 0.86, 1.0, 2.6).wide(kDark, 2.3, 0.22, 0.85, 2.72, 2.84).tipped(kDark, 0, 0.26, 3.05, 2.3, 0.1, 0.62, 8);
    b.bar(kYellow, 0, 0.3, {-2.35, 2.9}, {-1.3, 0.9}, 0.3).bar(kYellow, 0, 0.24, {-2.75, 1.4}, {-2.35, 2.9}, 0.26).wide(kDark, 0.7, 0.85, 1.4, -2.95, -2.5);
    b.pair(kDark, 0.7, 0.9, 0.3, 1.1, -1.6, -1.42).box(kDark, 0.3, 0.4, 1.5, 2.1, 1.2, 1.3);
    beacon(b, 0, 2.75, -0.4);
    b.wide(kLamp, 1.0, 2.5, 2.62, 0.44, 0.52).wide(kTail, 1.4, 1.06, 1.18, -1.13, -1.0);
    b.open_axle(1.35, 1.9, 0.86, 0.36, kWhite).open_axle(-0.75, 2.16, 1.35, 0.45, kWhite);
    VehicleKind backhoe{"backhoe loader", 6.4, 2.34, 2.95, 2.1, 7, 0, kCountry, {depot.add(b.done())}};
    backhoe.middle = 0.2;
    backhoe.seats = {{0, 1.25, -0.4}};
    works_lamps(depot, backhoe, 0.5, 2.48, 0.52, 1.05, -1.13, 0, 2.75, -0.4);
    depot.kind(std::move(backhoe));

    Shape w("wheel loader");
    w.wide(kYellow, 1.9, 0.8, 1.75, -2.6, -0.7).slope(kYellow, 0, 1.88, {-2.6, 1.8}, {-0.7, 2.0}, 0.3).wide(kDark, 1.92, 1.0, 1.55, -2.4, -1.9).wide(kDark, 0.9, 0.6, 1.2, -0.8, 1.6);
    cabin(w, 0, 1.44, 1.35, 3.0, -0.85, 0.5, kYellow);
    for (const double x : {-0.5, 0.5}) {
        w.bar(kYellow, x, 0.22, {0.7, 1.6}, {2.9, 0.7}, 0.32);
    }
    w.wide(kDark, 2.5, 0.12, 1.2, 2.85, 3.0).tipped(kDark, 0, 0.16, 3.4, 2.5, 0.1, 0.95, 4).pair(kDark, 1.17, 1.24, 0.15, 0.9, 2.95, 3.7).wide("gravel", 2.3, 0.2, 0.75, 2.98, 3.6);
    beacon(w, 0.4, 3.0, -0.2);
    w.pair(kLamp, 0.5, 0.75, 1.5, 1.7, 0.55, 0.7).wide(kTail, 1.7, 1.5, 1.64, -2.63, -2.5);
    w.open_axle(1.35, 2.3, 1.4, 0.55, kYellow, 0.5).open_axle(-1.6, 2.3, 1.4, 0.55, kYellow, 0.5);
    VehicleKind loader{"wheel loader", 6.6, 2.54, 3.2, 2.95, 6, 0, only(Way::dirt), {depot.add(w.done())}};
    loader.middle = 0.55;
    loader.seats = {{0, 1.7, -0.3}};
    works_lamps(depot, loader, 0.74, 1.52, 0.7, 1.5, -2.63, 0.4, 3.0, -0.2);
    depot.kind(std::move(loader));

    Shape d("bulldozer");
    tracks(d, 0.6, 1.15, 1.0, 1.9);
    d.wide(kYellow, 1.1, 0.7, 1.75, 0.0, 1.85).wide(kDark, 1.12, 0.85, 1.55, 1.4, 1.87).wide(kYellow, 1.7, 0.9, 1.5, -1.6, 0.05);
    cabin(d, 0, 1.4, 1.4, 2.85, -1.2, 0.05, kYellow);
    d.wide(kYellow, 2.5, 0.12, 1.3, 2.25, 2.4).tipped(kSteel, 0, 0.2, 2.46, 2.52, 0.3, 0.12, 20).pair(kYellow, 1.16, 1.26, 0.45, 0.65, -0.3, 2.3).box(kDark, 0.25, 0.37, 1.75, 2.6, 1.0, 1.12);
    d.wide(kDark, 0.5, 0.5, 1.3, -2.4, -1.6).pair(kDark, 0.35, 0.5, 0.1, 1.2, -2.55, -2.4);
    beacon(d, 0, 2.85, -0.8);
    VehicleKind dozer{"bulldozer", 5.1, 2.56, 3.05, 2.4, 1.5, 0, kNowhere, {depot.add(d.done())}};
    dozer.seats = {{0, 1.5, -0.5}};
    depot.beacon(dozer.shows, 0, 2.85, 3.03, -0.8);
    depot.kind(std::move(dozer));
}

void other_machines(Depot& depot) {
    Shape r("road roller");
    r.wide(kYellow, 1.3, 0.9, 1.7, -2.0, -0.35).wide(kDark, 1.32, 1.05, 1.5, -1.9, -1.5).wide(kDark, 0.7, 0.6, 1.0, -0.6, 0.6).pair(kYellow, 0.98, 1.1, 0.45, 0.85, 0.3, 2.15).wide(kYellow, 2.1, 0.75, 0.98, 0.35, 0.55);
    r.tipped(kSteel, 0, 0.62, 1.3, 1.9, 1.24, 0.74, 0).tipped(kSteel, 0, 0.62, 1.3, 1.88, 0.74, 1.24, 0).tipped(kSteel, 0, 0.62, 1.3, 1.86, 1.0, 1.0, 0).tipped(kDark, 0, 0.62, 1.3, 2.16, 0.24, 0.24, 0);
    r.pair(kBlack, 0.62, 0.7, 1.0, 3.05, -0.5, -0.42).pair(kBlack, 0.62, 0.7, 1.6, 3.05, -1.5, -1.42).wide(kYellow, 1.55, 3.05, 3.16, -1.65, 0.0).wide(kBlack, 0.6, 1.68, 1.8, -1.1, -0.65).wide(kBlack, 0.6, 1.8, 2.2, -1.22, -1.1);
    beacon(r, 0, 3.16, -0.8);
    r.open_axle(-1.2, 1.9, 1.2, 0.5, kYellow);
    VehicleKind roller{"road roller", 4.4, 2.24, 3.34, 2.5, 1.5, 0, kNowhere, {depot.add(r.done())}};
    roller.seats = {{0, 1.8, -0.85}};
    depot.beacon(roller.shows, 0, 3.16, 3.34, -0.8);
    depot.kind(std::move(roller));

    // Its skip is ahead of the driver.
    Shape d("dumper");
    d.wide(kDark, 1.0, 0.5, 0.85, -1.5, 1.4).wide(kYellow, 1.2, 0.7, 1.25, -1.55, -0.75).wide(kBlack, 0.6, 1.24, 1.36, -0.75, -0.3).wide(kBlack, 0.6, 1.3, 1.72, -0.86, -0.75).wide(kYellow, 1.3, 0.72, 0.84, -0.75, 0.1);
    d.wide(kYellow, 1.7, 0.9, 1.5, 0.2, 1.75).slope(kYellow, 0, 1.68, {1.5, 1.5}, {2.05, 1.5}, 0.3).slope(kYellow, 0, 1.66, {1.3, 0.9}, {2.0, 1.42}, 0.1).wide("coarse_dirt", 1.5, 1.3, 1.66, 0.3, 1.85);
    d.pair(kBlack, 0.5, 0.58, 0.8, 2.6, -1.0, -0.92).wide(kBlack, 1.16, 2.5, 2.6, -1.01, -0.91).bar(kBlack, 0, 0.06, {-0.2, 1.62}, {0.05, 0.85}, 0.06);
    beacon(d, 0, 2.6, -0.96);
    d.open_axle(1.0, 1.9, 0.95, 0.45, kWhite).open_axle(-1.0, 1.8, 0.95, 0.45, kWhite);
    VehicleKind dumper{"dumper", 3.65, 2.0, 2.8, 2.0, 4, 0, kNowhere, {depot.add(d.done())}};
    dumper.middle = 0.25;
    dumper.seats = {{0, 1.36, -0.5}};
    depot.beacon(dumper.shows, 0, 2.6, 2.78, -0.96);
    depot.kind(std::move(dumper));

    const auto forklift = [](std::string_view paint, std::string_view load) {
        Shape s(std::format("forklift {}", paint));
        s.wide(paint, 1.1, 0.25, 0.75, -1.1, 0.75).wide(paint, 1.08, 0.72, 1.1, -1.12, -0.2).wide(kDark, 1.12, 0.3, 0.6, -1.14, -0.9).wide(kBlack, 0.55, 1.08, 1.18, -0.6, -0.15).wide(kBlack, 0.55, 1.15, 1.55, -0.72, -0.6);
        s.pair(kBlack, 0.46, 0.54, 0.7, 2.42, 0.55, 0.63).pair(kBlack, 0.46, 0.54, 1.05, 2.42, -0.95, -0.87).wide(kBlack, 1.1, 2.42, 2.5, -1.0, 0.7);
        s.pair(kSteel, 0.3, 0.42, 0.1, 2.45, 0.8, 0.94).wide(kSteel, 0.8, 2.35, 2.45, 0.82, 0.92).wide(kDark, 0.9, 0.3, 0.7, 0.93, 1.0).pair(kDark, 0.2, 0.34, 0.24, 0.3, 0.98, 1.95);
        s.bar(kBlack, 0, 0.06, {0.12, 1.42}, {0.4, 0.75}, 0.06);
        if (!load.empty()) {
            s.wide("oak_planks", 1.0, 0.3, 0.42, 1.02, 1.95).wide(load, 0.92, 0.42, 1.2, 1.06, 1.9);
        }
        beacon(s, 0, 2.5, -0.2);
        s.axle(0.5, 1.14, 0.6, kWhite).axle(-0.75, 1.06, 0.5, kWhite);
        return s.done();
    };
    VehicleKind lift{"forklift", 3.2, 1.2, 2.68, 1.25, 3, 0, kNowhere, {depot.add(forklift("orange_concrete", "barrel[facing=up]")), depot.add(forklift("orange_concrete", "")), depot.add(forklift(kYellow, "bricks")), depot.add(forklift("red_concrete", "white_wool"))}};
    lift.middle = 0.4;
    lift.seats = {{0, 1.18, -0.35}};
    depot.beacon(lift.shows, 0, 2.5, 2.68, -0.2);
    depot.kind(std::move(lift));

    // A platform on crossed arms, for work at a wall.
    Shape p("lifting platform");
    p.wide("orange_concrete", 1.2, 0.3, 0.75, -1.15, 1.15).wide(kDark, 1.22, 0.4, 0.55, -0.9, 0.9);
    for (int i = 0; i < 3; ++i) {
        const double y = 0.75 + i * 0.62;
        p.bar(kSteel, 0.4, 0.1, {-0.95, y}, {0.95, y + 0.62}, 0.1).bar(kSteel, -0.4, 0.1, {-0.95, y + 0.62}, {0.95, y}, 0.1);
    }
    p.wide(kDark, 1.2, 2.62, 2.74, -1.2, 1.2).pair("orange_concrete", 0.54, 0.6, 3.68, 3.76, -1.2, 1.2).wide("orange_concrete", 1.2, 3.68, 3.76, -1.2, -1.14).wide("orange_concrete", 1.2, 3.68, 3.76, 1.14, 1.2);
    p.pair("orange_concrete", 0.54, 0.6, 2.7, 3.7, -1.2, -1.14).pair("orange_concrete", 0.54, 0.6, 2.7, 3.7, 1.14, 1.2);
    p.axle(0.8, 1.26, 0.45).axle(-0.8, 1.26, 0.45);
    depot.kind({"lifting platform", 2.45, 1.3, 3.76, 1.6, 1, 0, kNowhere, {depot.add(p.done())}});
}

// ---- Farm ----

constexpr double kTractorSeatY = 1.3, kTractorSeatZ = -0.6;

Model farm_tractor(std::string_view paint, bool cab) {
    const std::string_view rim = paint == "green_concrete" ? kYellow : kWhite;
    Shape s(std::format("{} {}", cab ? "tractor" : "old tractor", paint));
    s.wide(paint, 0.84, 0.82, 1.42, 0.15, 1.75).slope(paint, 0, 0.82, {0.1, 1.55}, {1.73, 1.42}, 0.2).wide(kBlack, 0.7, 0.85, 1.32, 1.65, 1.77).wide(kDark, 0.6, 0.5, 0.86, -1.3, 1.6);
    s.wide(kLamp, 0.74, 1.12, 1.24, 1.68, 1.785).wide(kBlack, 0.4, 1.1, 1.26, 1.68, 1.8).box(kBlack, 0.24, 0.33, 1.5, cab ? 2.5 : 2.2, 1.0, 1.09);
    s.pair(paint, 0.6, 1.12, 1.56, 1.65, -1.45, -0.2).wide(paint, 1.2, 0.8, 1.2, -1.35, 0.12).pair(kTail, 0.9, 1.08, 1.45, 1.57, -1.48, -1.4);
    s.wide(kBlack, 0.56, 1.18, 1.3, -0.85, -0.35).wide(kBlack, 0.56, 1.3, 1.72, -0.97, -0.85);
    if (cab) {
        s.pair(kBlack, 0.6, 0.68, 1.6, 2.72, -1.25, -1.17).pair(kBlack, 0.6, 0.68, 1.2, 2.72, 0.08, 0.16).wide(paint, 1.5, 2.72, 2.86, -1.4, 0.3);
        s.wide(kClear, 1.2, 1.6, 2.7, 0.1, 0.13);
    } else {
        s.bar(kBlack, 0, 0.06, {-0.15, 1.72}, {0.15, 1.4}, 0.06).tipped(kBlack, 0, 1.72, -0.16, 0.42, 0.42, 0.05, -50);
    }
    s.open_axle(-0.8, 2.2, 1.55, 0.5, rim, 0.5).open_axle(1.25, 1.7, 0.95, 0.34, rim, 0.5);
    return s.done();
}

Model hay_trailer() {
    Shape s("hay trailer");
    s.wide("oak_planks", 2.2, 0.95, 1.08, -2.4, 2.2).wide(kDark, 1.0, 0.72, 0.95, -2.2, 2.2).wide(kDark, 0.16, 0.6, 0.76, 2.1, 3.1).wide("oak_planks", 2.1, 1.05, 2.0, 2.08, 2.18);
    s.wide("hay_block", 2.1, 1.08, 2.0, -2.3, -0.1).wide("hay_block", 2.1, 1.08, 2.0, -0.06, 2.0).wide("hay_block", 1.96, 2.0, 2.85, -2.1, 0.3).wide("hay_block", 1.96, 2.0, 2.85, 0.34, 1.8);
    s.wide(kTail, 2.0, 0.78, 0.9, -2.42, -2.3).wide("oak_planks", 1.3, 0.76, 0.92, -2.435, -2.3);
    s.open_axle(1.3, 2.24, 0.85, 0.32, kWhite).open_axle(-1.4, 2.24, 0.85, 0.32, kWhite);
    return s.done();
}

Model grain_trailer(std::string_view paint, std::string_view load) {
    Shape s(std::format("grain trailer {}", load));
    s.wide(paint, 2.3, 0.95, 1.75, -2.3, 2.2).wide(paint, 2.36, 1.7, 1.8, -2.33, 2.23).wide(load, 2.1, 1.7, 1.88, -2.2, 2.1).tipped(load, 0, 1.78, 0, 1.6, 0.6, 0.6, 45);
    s.wide(kDark, 1.0, 0.7, 0.96, -2.2, 2.2).wide(kDark, 0.16, 0.6, 0.76, 2.1, 3.1);
    s.wide(kDark, 2.32, 1.0, 1.7, -0.8, -0.72).wide(kDark, 2.32, 1.0, 1.7, 0.7, 0.78);
    s.wide(kTail, 2.1, 1.02, 1.14, -2.32, -2.2).wide(paint, 1.3, 1.0, 1.16, -2.335, -2.2);
    s.open_axle(0.6, 2.2, 0.95, 0.36, kWhite).open_axle(-0.7, 2.2, 0.95, 0.36, kWhite);
    return s.done();
}

// Folded up behind the tractor for the road.
Model plough() {
    Shape s("plough");
    s.wide("blue_concrete", 1.5, 1.0, 1.2, 0.9, 1.1).bar("blue_concrete", 0, 0.2, {-1.2, 1.15}, {1.0, 1.1}, 0.2).wide(kDark, 0.9, 0.7, 0.82, 1.0, 1.75);
    for (int i = 0; i < 4; ++i) {
        const double z = -1.1 + i * 0.62, x = -0.45 + i * 0.3;
        s.box("blue_concrete", x - 0.05, x + 0.05, 0.5, 1.15, z, z + 0.12).facing(kBright, x, 0.45, z + 0.05, 0.08, 0.42, 0.62, -35);
    }
    s.wheel(0.55, -1.15, 0.14, 0.55, kTyre, kWhite);
    return s.done();
}

void farm_tractors(Depot& depot) {
    const std::vector<std::string> farmers{"villager|profession=farmer", "villager|profession=shepherd"};
    VehicleKind plain{"tractor", 3.6, 2.26, 2.86, 2.05, 6, 0, kCountry, {depot.add(farm_tractor("green_concrete", true)), depot.add(farm_tractor("red_concrete", true)), depot.add(farm_tractor("blue_concrete", true))}};
    plain.seat_y = kTractorSeatY;
    plain.seat_z = kTractorSeatZ;
    plain.seats = {{0, kTractorSeatY, kTractorSeatZ}};
    plain.crew = {{Crew::Role::rider, farmers}};
    depot.lamps(plain.shows, {0.22, 0.37, 1.12, 1.24, 1.785, 0.9, 1.08, 1.45, 1.57, -1.48});
    // The same models serve the tractors that pull something, and are moved only once.
    const auto pulling = [&](std::string name, double speed, double length, std::vector<std::uint16_t> trailers) {
        VehicleKind kind = plain;
        kind.name = std::move(name);
        kind.top_speed = speed;
        kind.trailer_length = length;
        kind.trailer_looks = std::move(trailers);
        return kind;
    };
    VehicleKind hay = pulling("tractor with trailer", 5, 4.9, {depot.add(hay_trailer()), depot.add(grain_trailer("red_terracotta", "smooth_sandstone")), depot.add(grain_trailer("green_concrete", "raw_gold_block"))});
    depot.rear_lamps(hay.trailer_shows, {0.7, 1.0, 0.8, 0.9, 2.4, 0.7, 1.0, 0.8, 0.9, -2.42});
    VehicleKind with_plough = pulling("tractor with plough", 5, 2.8, {depot.add(plough())});
    depot.kind(plain);
    depot.kind(std::move(hay));
    depot.kind(std::move(with_plough));

    VehicleKind old = plain;
    old.name = "old tractor";
    old.top_speed = 4;
    old.height = 2.5;
    old.looks = {depot.add(farm_tractor("red_terracotta", false)), depot.add(farm_tractor("light_blue_terracotta", false))};
    depot.kind(std::move(old));
}

void harvesters(Depot& depot) {
    const auto combine = [](std::string_view paint, bool in_the_field) {
        Shape s(std::format("combine harvester {}{}", paint, in_the_field ? ", cutting" : ""));
        const std::string_view rim = paint == "green_concrete" ? kYellow : kWhite;
        s.wide(paint, 2.3, 1.0, 2.7, -2.9, 1.1).slope(paint, 0, 2.28, {-3.7, 1.7}, {-2.8, 2.7}, 0.9).wide(kDark, 2.32, 1.2, 1.6, -2.6, 0.6).wide(paint, 2.0, 2.7, 3.05, -2.2, 0.2).wide("raw_gold_block", 1.8, 3.0, 3.1, -2.1, 0.1);
        s.wide(kGlass, 1.7, 1.75, 2.95, 1.05, 2.3).wide(paint, 1.82, 2.93, 3.12, 0.95, 2.5).wide(paint, 1.74, 1.5, 1.95, 1.0, 2.32).pair(kGlass, 0.95, 1.2, 2.3, 2.75, 2.2, 2.28);
        s.bar(paint, 1.0, 0.3, {-2.6, 2.85}, {0.4, 2.95}, 0.3).bar(kDark, 0, 1.1, {1.4, 1.5}, {3.0, 0.65}, 0.5);
        const double head = in_the_field ? 5.0 : 2.5;
        s.wide(paint, head, 0.25, 1.05, 2.95, 3.15).wide(kDark, head - 0.1, 0.2, 0.32, 3.1, 4.0);
        for (const double turn : {0.0, 45.0}) {
            s.tipped("red_concrete", 0, 0.85, 3.65, head - 0.2, 0.08, 0.9, turn).tipped("red_concrete", 0, 0.85, 3.65, head - 0.22, 0.9, 0.08, turn);
        }
        beacon(s, 0.6, 3.12, 1.6);
        s.wide(kLamp, 1.6, 2.97, 3.07, 2.4, 2.52).pair(kTail, 0.8, 1.05, 1.75, 1.9, -3.75, -3.4);
        s.open_axle(1.2, 2.5, 1.6, 0.6, rim, 0.5).open_axle(-2.2, 2.2, 1.05, 0.4, rim, 0.5);
        return s.done();
    };
    for (const bool in_the_field : {false, true}) {
        VehicleKind kind{in_the_field ? "combine harvester at work" : "combine harvester", 7.9, in_the_field ? 5.0 : 2.54, 3.3, 3.4, in_the_field ? 2.0 : 5.0, 0, in_the_field ? kNowhere : kCountry, {depot.add(combine("green_concrete", in_the_field)), depot.add(combine("red_concrete", in_the_field))}};
        kind.middle = 0.2;
        kind.seats = {{0, 1.75, 1.6}};
        works_lamps(depot, kind, 0.7, 2.92, 2.52, 1.75, -3.75, 0.6, 3.12, 1.6);
        depot.kind(std::move(kind));
    }
}

}  // namespace

void add_machines(Depot& depot) {
    diggers(depot);
    other_machines(depot);
}

void add_farm_vehicles(Depot& depot) {
    farm_tractors(depot);
    harvesters(depot);
}
