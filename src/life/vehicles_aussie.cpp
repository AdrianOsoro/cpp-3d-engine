// What Australian roads have besides: utes with trays and canopies, four-wheel drives fitted out for the bush, caravans
// and boats behind them, and vans that sell coffee. Like all vehicles they are drawn for traffic on the right.
#include <format>

#include "life/vehicle_shape.hpp"

using namespace vehicle_blocks;

namespace {

constexpr std::uint16_t kAnywhere = only(Way::freeway) | only(Way::paved) | only(Way::street) | only(Way::boulevard);
constexpr std::uint16_t kRough = kAnywhere | only(Way::dirt);

// Tubes ahead of the grille, against kangaroos.
void bull_bar(Shape& s, double front, double low, double high) {
    s.wide(kBright, 1.7, low, low + 0.1, front + 0.03, front + 0.13).wide(kBright, 1.3, high - 0.07, high, front + 0.05, front + 0.12);
    s.pair(kBright, 0.36, 0.45, low + 0.05, high - 0.02, front + 0.04, front + 0.11);
}

// ---- Utes ----

constexpr double kUteLength = 5.1, kUteHalf = kUteLength / 2, kWall = -0.25;
const CarPlan kUte{kUteLength, 1.96, 1.84, 0.46, 1.04, 1.16, 1.3, 0.7, kWall, kWall, 1.6, -1.5, 0.84, {{-0.15, 0.75}}, -0.12, 0.9};

Shape ute(const std::string& name, std::string_view paint) {
    Shape s = car_shape(name, kUte, paint);
    s.wide(kBlack, 2.0, 0.44, 0.84, -kUteHalf + 0.02, kWall - 0.1);  // the chassis under the tray
    bull_bar(s, kUteHalf, 0.58, 1.06);
    return s;
}

// An aluminium tray with a rack behind the cab.
Model tray_ute(std::string_view paint, std::string_view load) {
    Shape s = ute("tray ute", paint);
    s.wide(kSteel, 2.06, 0.82, 1.2, -kUteHalf - 0.005, kWall - 0.08).wide(kDark, 1.92, 1.15, 1.21, -kUteHalf + 0.08, kWall - 0.14);
    s.pair(kSteel, 0.86, 0.94, 1.2, 1.98, kWall - 0.2, kWall - 0.12).wide(kSteel, 1.88, 1.9, 1.98, kWall - 0.21, kWall - 0.11);
    if (load == "ladder") {
        s.box("yellow_concrete", 0.2, 0.28, 2.0, 2.08, -2.5, 1.0).box("yellow_concrete", 0.6, 0.68, 2.0, 2.08, -2.5, 1.0);
        s.pair(kSteel, 0.86, 0.94, 1.2, 1.98, -2.4, -2.32).wide(kSteel, 1.88, 1.9, 1.98, -2.41, -2.31);
        s.wide("orange_concrete", 1.5, 1.2, 1.55, -1.1, -0.5);  // the tool box
    } else if (!load.empty()) {
        s.wide(load, 1.5, 1.2, 1.75, -2.2, -0.7);
    }
    return s.done();
}

// A closed canopy with doors along its sides, and a rack for ladders and pipes above it.
Model canopy_ute(std::string_view paint, std::string_view canopy) {
    Shape s = ute("canopy ute", paint);
    s.wide(canopy, 2.04, 0.82, 1.94, -kUteHalf - 0.005, kWall - 0.12);
    s.wide(kDark, 2.055, 1.0, 1.84, -2.4, -1.5).wide(kDark, 2.055, 1.0, 1.84, -1.4, -0.5).wide(canopy, 2.07, 1.04, 1.8, -2.36, -1.54).wide(canopy, 2.07, 1.04, 1.8, -1.36, -0.54);
    s.pair(kBlack, 0.86, 0.92, 1.94, 2.06, -2.4, -0.45).tube("white_concrete", 0.4, 2.1, -0.9, 0.18, 3.1);
    return s.done();
}

void utes(Depot& depot) {
    const auto add = [&](std::string name, double height, std::vector<std::uint16_t> looks) {
        VehicleKind kind = car_kind(depot, std::move(name), kUte, 15, kRough, std::move(looks));
        kind.length = kUteLength + 0.28;
        kind.width = 2.12;
        kind.height = height;
        kind.seats = rows_of_seats(0.6, 1.96, 0.35, 1, 1);
        return kind;
    };
    VehicleKind tray = add("tray ute", 2.08, {depot.add(tray_ute("white_concrete", "ladder")), depot.add(tray_ute("white_concrete", "")), depot.add(tray_ute("red_terracotta", "hay_block")), depot.add(tray_ute("gray_concrete", "ladder")), depot.add(tray_ute("smooth_sandstone", ""))});
    VehicleKind canopy = add("canopy ute", 2.2, {depot.add(canopy_ute("white_concrete", "white_concrete")), depot.add(canopy_ute("gray_concrete", "black_concrete")), depot.add(canopy_ute("white_concrete", "light_gray_concrete")), depot.add(canopy_ute("blue_terracotta", "light_gray_concrete"))});

    // A box trailer with cage sides, full of branches or a mower.
    VehicleKind towing = tray;
    towing.name = "ute with trailer";
    towing.top_speed = 13;
    towing.trailer_length = 3.0;
    for (const std::string_view load : {"oak_leaves[persistent=true]", "coarse_dirt", ""}) {
        Shape t(std::format("box trailer {}", load));
        t.wide(kDark, 1.7, 0.5, 0.62, -1.4, 1.0).pair("green_concrete", 0.8, 0.86, 0.6, 1.0, -1.42, 1.0).wide("green_concrete", 1.7, 0.6, 1.0, -1.44, -1.38).wide("green_concrete", 1.7, 0.6, 1.0, 0.96, 1.02);
        t.pair(kSteel, 0.8, 0.84, 1.4, 1.45, -1.4, 0.98).pair(kSteel, 0.8, 0.84, 1.0, 1.42, -1.4, -1.35).pair(kSteel, 0.8, 0.84, 1.0, 1.42, 0.93, 0.98).wide(kDark, 0.12, 0.5, 0.6, 0.9, 1.95);
        if (!load.empty()) {
            t.wide(load, 1.58, 0.62, 1.2, -1.3, 0.9);
        }
        t.wide(kTail, 1.6, 0.66, 0.78, -1.47, -1.4).wide("green_concrete", 1.1, 0.64, 0.8, -1.485, -1.4);
        t.open_axle(-0.25, 2.0, 0.6, 0.18, kWhite);
        towing.trailer_looks.push_back(depot.add(t.done()));
    }
    depot.rear_lamps(towing.trailer_shows, {0.55, 0.8, 0.66, 0.78, 1.4, 0.55, 0.8, 0.66, 0.78, -1.47});
    depot.kind(std::move(tray));
    depot.kind(std::move(canopy));
    depot.kind(std::move(towing));
}

// ---- Four-wheel drives and what they tow ----

Model caravan(std::string_view stripe) {
    Shape s(std::format("caravan {}", stripe));
    s.wide(kWhite, 2.24, 0.55, 2.7, -2.5, 1.7).slope(kWhite, 0, 2.22, {1.6, 2.7}, {2.15, 1.7}, 0.5).wide(kWhite, 2.23, 0.56, 1.75, 1.6, 2.12);
    s.wide(kDark, 2.255, 0.5, 0.95, -2.52, 2.13).wide(stripe, 2.262, 1.05, 1.2, -2.45, 2.0);
    s.wide(kGlass, 2.265, 1.5, 2.15, -2.1, -1.1).box(kGlass, 1.0, 1.133, 1.5, 2.15, 0.2, 1.3).slope(kGlass, 0, 1.5, {1.75, 2.5}, {2.05, 1.95}, 0.1, 0.02);
    s.box(kSteel, -1.14, -1.0, 0.7, 2.4, 0.4, 1.1).box(kGlass, -1.15, -1.0, 1.6, 2.2, 0.5, 1.0);  // the door, on the footpath's side
    s.box("light_gray_wool", -1.24, -1.08, 2.5, 2.62, -2.2, 1.2);                                     // the rolled-up awning
    s.wide(kSteel, 0.8, 2.68, 2.88, -1.0, -0.2).wide(kGlass, 1.4, 1.6, 2.2, -2.515, -2.4);
    s.wide(kTail, 2.1, 0.98, 1.14, -2.55, -2.4).wide(kWhite, 1.4, 0.96, 1.16, -2.565, -2.4);
    s.wide(kDark, 0.14, 0.5, 0.62, 2.0, 3.05).tube(kSteel, 0.3, 0.85, 2.45, 0.32, 0.5);  // the drawbar and the gas bottle
    s.open_axle(-0.7, 2.3, 0.68, 0.22, kWhite).open_axle(0.05, 2.3, 0.68, 0.22, kWhite);
    return s.done();
}

// A tinny on its trailer, bow first, with the outboard tipped up.
Model boat_trailer(std::string_view paint) {
    Shape s(std::format("boat trailer {}", paint));
    s.pair(kSteel, 0.5, 0.6, 0.5, 0.6, -2.0, 1.6).wide(kSteel, 1.3, 0.5, 0.6, -2.0, -1.9).wide(kSteel, 0.12, 0.5, 0.6, 1.4, 2.95);
    s.wide(paint, 1.5, 0.66, 0.8, -2.0, 1.0).pair(paint, 0.72, 0.8, 0.7, 1.3, -2.0, 1.0).wide(paint, 1.56, 0.7, 1.25, -2.02, -1.94).wide(kSteel, 1.4, 1.05, 1.12, -1.1, -0.7).wide(kSteel, 1.4, 1.05, 1.12, 0.1, 0.5);
    s.plank(paint, 0.78, 0.98, 0.04, 2.3, 0.72, 1.36, 0.08).plank(paint, -0.78, 0.98, -0.04, 2.3, 0.72, 1.36, 0.08);
    s.tipped(kBlack, 0, 1.45, -2.2, 0.3, 0.42, 0.5, 25).tipped(kDark, 0, 1.12, -2.35, 0.12, 0.6, 0.14, 40);
    s.pair(kTail, 0.55, 0.8, 0.5, 0.62, -2.08, -1.98);
    s.open_axle(-0.6, 1.9, 0.6, 0.18, kWhite);
    return s.done();
}

void four_wheel_drives(Depot& depot) {
    const CarPlan p{4.9, 2.0, 2.0, 0.5, 1.12, 1.26, 1.2, 0.8, -2.2, -2.35, 1.6, -1.5, 0.92, {{-2.1, -1.3}, {-1.2, -0.35}, {-0.25, 0.85}}, -0.3, 0.92};
    VehicleKind four = car_kind(depot, "touring four-wheel drive", p, 15, kRough, depot.painted([&](std::string_view paint) {
        Shape s = car_shape("touring four-wheel drive", p, paint);
        bull_bar(s, 2.45, 0.62, 1.16);
        s.pair(kLamp, 0.12, 0.32, 0.86, 1.04, 2.5, 2.585);
        s.wide(kBlack, 1.6, 2.06, 2.12, -2.1, 0.7).pair(kBlack, 0.7, 0.78, 1.98, 2.08, -1.9, 0.5);
        s.box("green_wool", -0.6, 0.35, 2.12, 2.42, -1.9, -0.9).box("smooth_sandstone", 0.42, 0.7, 2.12, 2.5, -1.8, -1.3).box("red_concrete", 0.42, 0.7, 2.12, 2.45, -1.2, -0.85);
        s.box("light_gray_wool", -1.03, -0.86, 1.98, 2.12, -1.9, 0.4);                                        // the awning
        s.box(kBlack, 0.94, 1.04, 1.1, 2.05, 0.92, 1.04).box(kBlack, 0.93, 1.05, 2.05, 2.2, 0.9, 1.12);       // a snorkel for fords
        s.box(kTyre, -0.62, 0.1, 0.9, 1.62, -2.66, -2.44).box(kSteel, -0.43, -0.09, 1.09, 1.43, -2.68, -2.6);  // the spare wheel
        return s.done();
    }, {{"white_concrete", 4}, {"smooth_sandstone", 2}, {"gray_concrete", 2}, {"green_terracotta", 1}, {"clay", 1}}));
    four.length = 5.3;
    four.height = 2.5;
    four.width = 2.1;
    const auto towing = [&](std::string name, double speed, double length, std::vector<std::uint16_t> trailers, const LampPlan& lamps) {
        VehicleKind kind = four;
        kind.name = std::move(name);
        kind.top_speed = speed;
        kind.width = 2.34;
        kind.ways = only(Way::freeway) | only(Way::paved) | only(Way::boulevard);
        kind.trailer_length = length;
        kind.trailer_looks = std::move(trailers);
        depot.rear_lamps(kind.trailer_shows, lamps);
        depot.kind(std::move(kind));
    };
    towing("four-wheel drive with caravan", 13, 5.2, {depot.add(caravan("blue_concrete")), depot.add(caravan("brown_terracotta")), depot.add(caravan("green_concrete"))}, {0.7, 1.05, 0.98, 1.14, 2.5, 0.7, 1.05, 0.98, 1.14, -2.55});
    towing("four-wheel drive with boat", 13, 5.0, {depot.add(boat_trailer("light_gray_concrete")), depot.add(boat_trailer("light_blue_concrete"))}, {0.55, 0.8, 0.5, 0.62, 2.0, 0.55, 0.8, 0.5, 0.62, -2.08});
    depot.kind(std::move(four));
}

// Coffee from the side of a van, a cup on its roof.
void coffee_vans(Depot& depot) {
    VehicleKind kind = car_kind(depot, "coffee van", van_plan(), 11, only(Way::street) | only(Way::boulevard), depot.painted([](std::string_view paint) {
        Shape s = car_shape("coffee van", van_plan(), paint);
        s.wide("smooth_sandstone", van_plan().width + 0.02, 0.6, 0.96, -2.5, 1.3).box(kGlass, -1.03, -0.9, 1.3, 1.95, -1.9, 0.1);
        s.post(kWhite, 0, -0.9, 0.5, 2.18, 2.75).post("brown_concrete", 0, -0.9, 0.56, 2.7, 2.82);
        return s.done();
    }, {{"brown_terracotta"}, {"cyan_terracotta"}, {"black_concrete"}}));
    kind.height = 2.82;
    kind.seats = rows_of_seats(0.85, 2.0, 0.95, 1, 1);
    Shape hatch("open coffee hatch");
    hatch.box("spruce_planks", -1.34, -1.0, 1.24, 1.3, -1.9, 0.1).box("smooth_sandstone", -1.07, -0.98, 1.3, 1.95, -1.88, 0.08);
    hatch.box(kSteel, -1.28, -1.05, 1.3, 1.62, -1.6, -1.1).box(kWhite, -1.3, -1.2, 1.3, 1.42, -0.6, -0.5).box(kWhite, -1.3, -1.2, 1.3, 1.42, -0.4, -0.3);
    hatch.leaning("brown_wool", -1.42, 1.96, -0.9, 0.9, 0.05, 2.1, 20);
    kind.open_doors.assign(kind.looks.size(), depot.add(hatch.done()));
    depot.kind(std::move(kind));
}

}  // namespace

void add_australians(Depot& depot) {
    utes(depot);
    four_wheel_drives(depot);
    coffee_vans(depot);
}
