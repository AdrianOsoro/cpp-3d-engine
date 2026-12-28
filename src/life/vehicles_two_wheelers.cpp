// Motorcycles, scooters, bicycles and quads. Their riders are people of the game who sit on them.
#include <format>

#include "life/vehicle_shape.hpp"

using namespace vehicle_blocks;

namespace {

constexpr std::uint16_t kAnywhere = only(Way::freeway) | only(Way::paved) | only(Way::street) | only(Way::boulevard);
constexpr std::uint16_t kInTown = only(Way::street) | only(Way::boulevard);
constexpr std::uint16_t kQuiet = only(Way::street) | only(Way::paved) | only(Way::dirt);

struct Saddle {
    double y, z;
};

VehicleKind ridden(std::string name, double length, double width, double wheelbase, double speed, std::uint16_t ways, std::vector<std::uint16_t> looks, Saddle saddle, std::string_view clothes) {
    VehicleKind kind{std::move(name), length, width, saddle.y + 1.2, wheelbase, speed, 0, ways, std::move(looks)};
    kind.seat_y = saddle.y;
    kind.seat_z = saddle.z;
    kind.crew = {{Crew::Role::rider, dressed(clothes)}};
    kind.seats = {{0, saddle.y, saddle.z}};
    return kind;
}

// A single lamp at each end: half of it on either side of the middle line.
LampPlan single(double half, double y0, double y1, double front, double back_y0, double back_y1, double back) { return {0, half, y0, y1, front, 0, half, back_y0, back_y1, back}; }

void slim_wheels(Shape& s, double front, double back, double width, double diameter, std::string_view hub, double hub_share) {
    s.wheel(0, front, width, diameter, kTyre, hub, hub_share).wheel(0, back, width * 1.2, diameter, kTyre, hub, hub_share);
}

constexpr Saddle kRoadster{0.82, -0.25}, kRacer{0.86, -0.3}, kTourer{0.8, -0.25}, kScooter{0.8, -0.35}, kBicycle{0.95, -0.28}, kQuad{0.88, -0.2};

Model roadster(std::string_view paint) {
    Shape s(std::format("motorcycle {}", paint));
    s.wide(paint, 0.34, 0.68, 0.98, 0.0, 0.52).wide(kBlack, 0.32, 0.7, 0.82, -0.8, 0.04).wide(kSteel, 0.42, 0.3, 0.68, -0.28, 0.36);
    s.pair(kBright, 0.17, 0.27, 0.24, 0.34, -0.95, 0.1);
    s.bar(kSteel, 0, 0.22, {0.5, 1.08}, {0.82, 0.34}, 0.07);
    s.wide(kBlack, 0.8, 1.06, 1.12, 0.42, 0.49).wide(kLamp, 0.22, 0.84, 1.04, 0.56, 0.72).wide(kTail, 0.18, 0.7, 0.8, -0.86, -0.78);
    s.wide(paint, 0.18, 0.7, 0.74, 0.5, 1.05);
    slim_wheels(s, 0.8, -0.72, 0.15, 0.68, kSteel, 0.55);
    return s.done();
}

Model racer(std::string_view paint) {
    Shape s(std::format("sports motorcycle {}", paint));
    s.wide(paint, 0.4, 0.36, 0.8, 0.0, 0.62).slope(paint, 0, 0.36, {0.2, 1.1}, {0.78, 0.78}, 0.3).slope(kGlass, 0, 0.26, {0.3, 1.2}, {0.58, 0.96}, 0.05);
    s.wide(paint, 0.3, 0.74, 1.0, -0.12, 0.3).wide(kBlack, 0.28, 0.74, 0.86, -0.55, -0.1).slope(paint, 0, 0.24, {-0.95, 1.06}, {-0.45, 0.82}, 0.12);
    s.wide(kDark, 0.36, 0.28, 0.72, -0.35, 0.05).wide(kBlack, 0.66, 0.96, 1.02, 0.3, 0.36);
    s.wide(kLamp, 0.26, 0.76, 0.86, 0.7, 0.8).wide(kTail, 0.18, 0.96, 1.03, -0.97, -0.88);
    slim_wheels(s, 0.76, -0.68, 0.16, 0.68, paint, 0.5);
    return s.done();
}

Model tourer(std::string_view paint, std::string_view second, bool blue) {
    Shape s(std::format("touring motorcycle {}", paint));
    s.wide(paint, 0.42, 0.62, 0.98, -0.02, 0.6).wide(kBlack, 0.38, 0.68, 0.8, -0.85, 0.0).wide(kSteel, 0.46, 0.28, 0.64, -0.3, 0.4);
    s.slope(paint, 0, 0.62, {0.38, 1.1}, {0.74, 0.8}, 0.2).slope(kClear, 0, 0.5, {0.36, 1.52}, {0.56, 1.06}, 0.03);
    s.pair(second, 0.2, 0.42, 0.42, 0.8, -1.0, -0.45).wide(second, 0.44, 0.84, 1.18, -1.1, -0.72);
    s.wide(kBlack, 0.82, 1.06, 1.12, 0.3, 0.37).wide(kLamp, 0.28, 0.82, 0.98, 0.66, 0.79).wide(kTail, 0.3, 0.9, 1.0, -1.12, -1.05);
    if (blue) {
        s.pair("blue_concrete", 0.2, 0.32, 1.0, 1.12, 0.56, 0.68).wide("yellow_concrete", 0.436, 0.72, 0.84, 0.0, 0.5);
    }
    slim_wheels(s, 0.86, -0.76, 0.17, 0.7, kSteel, 0.5);
    return s.done();
}

Model scooter(std::string_view paint, std::string_view box) {
    Shape s(std::format("scooter {}", paint));
    s.wide(paint, 0.4, 0.36, 0.7, -0.8, -0.05).wide(kBlack, 0.34, 0.68, 0.8, -0.75, -0.02).wide(paint, 0.36, 0.26, 0.34, -0.1, 0.42);
    s.slope(paint, 0, 0.42, {0.3, 1.0}, {0.52, 0.3}, 0.08).wide(paint, 0.22, 0.94, 1.12, 0.22, 0.42).wide(kBlack, 0.62, 1.08, 1.13, 0.24, 0.3);
    s.wide(kLamp, 0.16, 0.98, 1.1, 0.36, 0.45).wide(kTail, 0.2, 0.56, 0.66, -0.83, -0.76).wide(paint, 0.2, 0.46, 0.5, 0.36, 0.8);
    if (!box.empty()) {
        s.wide(box, 0.5, 0.82, 1.3, -1.15, -0.66).wide(kWhite, 0.52, 1.0, 1.12, -1.17, -0.68);
    }
    slim_wheels(s, 0.6, -0.55, 0.12, 0.46, kSteel, 0.5);
    return s.done();
}

Shape frame(const std::string& name, std::string_view paint) {
    Shape s(name + " " + std::string(paint));
    s.bar(paint, 0, 0.05, {-0.24, 0.84}, {0.42, 0.9}, 0.05).bar(paint, 0, 0.055, {-0.1, 0.34}, {0.44, 0.86}, 0.055).bar(paint, 0, 0.05, {-0.3, 0.94}, {-0.1, 0.34}, 0.05);
    s.bar(paint, 0, 0.09, {-0.6, 0.35}, {-0.1, 0.34}, 0.045).bar(paint, 0, 0.05, {0.38, 1.02}, {0.64, 0.35}, 0.05);
    s.wide(kBlack, 0.18, 0.9, 0.95, -0.42, -0.16);
    return s;
}

Model bicycle(std::string_view paint) {
    Shape s = frame("bicycle", paint);
    s.wide(kBlack, 0.56, 1.02, 1.07, 0.32, 0.38).wide(kDark, 0.26, 0.31, 0.37, -0.14, -0.02).wide(kLamp, 0.08, 0.92, 1.0, 0.44, 0.52).wide(kTail, 0.07, 0.74, 0.82, -0.42, -0.36);
    s.ring(kTyre, 0.64, 0.06, 0.7, 0.07, kSteel).ring(kTyre, -0.6, 0.06, 0.7, 0.07, kSteel);
    return s.done();
}

// A long front with a box for children or shopping.
Model cargo_bicycle(std::string_view paint) {
    Shape s = frame("cargo bicycle", paint);
    s.wide(kBlack, 0.56, 1.02, 1.07, 0.3, 0.36).wide("birch_planks", 0.56, 0.36, 0.44, 0.5, 1.3).pair("birch_planks", 0.26, 0.32, 0.4, 0.8, 0.48, 1.32).wide("birch_planks", 0.54, 0.4, 0.8, 0.48, 0.54).wide("birch_planks", 0.54, 0.4, 0.8, 1.26, 1.32);
    s.box("orange_wool", -0.22, 0.04, 0.44, 0.92, 0.6, 0.9).box("lime_wool", 0.02, 0.22, 0.44, 0.86, 0.95, 1.2);
    s.wide(kLamp, 0.1, 0.6, 0.7, 1.3, 1.36).wide(kTail, 0.07, 0.74, 0.82, -0.42, -0.36);
    s.ring(kTyre, 1.6, 0.06, 0.5, 0.06, kSteel).ring(kTyre, -0.6, 0.06, 0.7, 0.07, kSteel).bar(paint, 0, 0.05, {1.28, 0.5}, {1.6, 0.25}, 0.05);
    return s.done();
}

Model quad(std::string_view paint) {
    Shape s(std::format("quad bike {}", paint));
    s.wide(paint, 0.44, 0.5, 0.82, -0.2, 0.6).wide(kBlack, 0.4, 0.78, 0.88, -0.7, 0.12).wide(kDark, 0.5, 0.3, 0.52, -0.6, 0.6);
    s.pair(paint, 0.2, 0.6, 0.66, 0.74, 0.3, 0.92).pair(paint, 0.2, 0.6, 0.68, 0.76, -0.95, -0.3).wide(kDark, 0.8, 0.8, 0.85, -1.0, -0.62);
    s.bar(kDark, 0, 0.08, {0.16, 1.08}, {0.4, 0.76}, 0.06).wide(kBlack, 0.8, 1.06, 1.12, 0.12, 0.18).wide(kLamp, 0.4, 0.6, 0.72, 0.56, 0.64).wide(kTail, 0.5, 0.6, 0.68, -0.98, -0.6);
    s.open_axle(0.62, 1.12, 0.56, 0.28).open_axle(-0.62, 1.16, 0.56, 0.32);
    return s.done();
}

}  // namespace

void add_two_wheelers(Depot& depot) {
    VehicleKind road = ridden("motorcycle", 2.3, 0.85, 1.52, 19, kAnywhere, depot.painted(roadster, {{"red_concrete"}, {"gray_concrete", 2}, {"blue_concrete"}}), kRoadster, "head=netherite_helmet");
    depot.lamps(road.shows, single(0.1, 0.86, 1.02, 0.72, 0.7, 0.8, -0.86));
    depot.kind(std::move(road));

    VehicleKind fast = ridden("sports motorcycle", 2.2, 0.7, 1.44, 20, kAnywhere, depot.painted(racer, {{"lime_concrete"}, {"red_concrete"}, {"blue_concrete"}}), kRacer, "head=netherite_helmet;chest=netherite_chestplate");
    depot.lamps(fast.shows, single(0.12, 0.76, 0.86, 0.8, 0.96, 1.03, -0.97));
    depot.kind(std::move(fast));

    const LampPlan touring_lamps = single(0.13, 0.82, 0.98, 0.79, 0.9, 1.0, -1.12);
    VehicleKind tour = ridden("touring motorcycle", 2.5, 0.9, 1.62, 18, kAnywhere, {depot.add(tourer("clay", "gray_concrete", false)), depot.add(tourer("green_terracotta", "brown_terracotta", false))}, kTourer, "head=netherite_helmet;chest=leather_chestplate");
    tour.seats.push_back({0, 0.8, -0.62});
    depot.lamps(tour.shows, touring_lamps);
    depot.kind(std::move(tour));

    VehicleKind police = ridden("police motorcycle", 2.5, 0.9, 1.62, 19, kAnywhere, {depot.add(tourer(kWhite, "blue_concrete", true))}, kTourer, "head=diamond_helmet;chest=leather_chestplate");
    depot.lamps(police.shows, touring_lamps);
    depot.flashing(police.shows, kShiningBlue, 0.2, 0.32, 1.0, 1.12, 0.56, 0.68);
    depot.kind(std::move(police));

    const LampPlan scooter_lamps = single(0.08, 0.98, 1.1, 0.45, 0.56, 0.66, -0.83);
    VehicleKind small = ridden("scooter", 1.75, 0.7, 1.15, 11, kInTown | only(Way::paved), {depot.add(scooter("light_blue_terracotta", "")), depot.add(scooter("red_concrete", "")), depot.add(scooter("smooth_quartz", "")), depot.add(scooter("lime_terracotta", ""))}, kScooter, "head=iron_helmet");
    depot.lamps(small.shows, scooter_lamps);
    depot.kind(std::move(small));
    VehicleKind meals = ridden("delivery scooter", 2.1, 0.7, 1.15, 11, kInTown, {depot.add(scooter("red_concrete", "red_concrete")), depot.add(scooter("white_concrete", "orange_concrete"))}, kScooter, "head=iron_helmet");
    depot.lamps(meals.shows, scooter_lamps);
    depot.kind(std::move(meals));

    VehicleKind bike = ridden("bicycle", 2.1, 0.6, 1.24, 5, kQuiet, depot.painted(bicycle, {{"cyan_concrete"}, {"red_concrete"}, {"yellow_concrete"}, {"gray_concrete", 2}, {"white_concrete"}}), kBicycle, "");
    depot.lamps(bike.shows, single(0.04, 0.92, 1.0, 0.52, 0.74, 0.82, -0.42));
    depot.kind(std::move(bike));
    VehicleKind cargo = ridden("cargo bicycle", 2.9, 0.7, 2.2, 4, only(Way::street), depot.painted(cargo_bicycle, {{"green_concrete"}, {"blue_concrete"}}), kBicycle, "");
    cargo.middle = 0.42;
    depot.lamps(cargo.shows, single(0.05, 0.6, 0.7, 1.36, 0.74, 0.82, -0.42));
    depot.kind(std::move(cargo));

    VehicleKind four = ridden("quad bike", 2.1, 1.2, 1.24, 9, only(Way::dirt) | only(Way::paved), depot.painted(quad, {{"red_concrete"}, {"green_concrete"}}), kQuad, "head=iron_helmet");
    depot.lamps(four.shows, {0.04, 0.2, 0.6, 0.72, 0.64, 0.08, 0.25, 0.6, 0.68, -0.98});
    depot.kind(std::move(four));
}
