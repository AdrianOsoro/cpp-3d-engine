// Vans, pickups, campers and mobile shops.
#include <format>

#include "life/vehicle_shape.hpp"

using namespace vehicle_blocks;

const CarPlan& van_plan() {
    static const CarPlan plan{5.3, 2.02, 2.2, 0.3, 1.02, 1.24, 2.2, 1.45, -2.6, -2.6, 1.75, -1.6, 0.72, {{0.72, 1.5}}, 0.62, 0.95};
    return plan;
}
const CarPlan& high_van_plan() {
    static const CarPlan plan{6.0, 2.06, 2.65, 0.32, 1.06, 1.3, 2.55, 1.75, -2.95, -2.95, 2.05, -1.75, 0.74, {{1.05, 1.85}}, 0.95, 0.97, false};
    return plan;
}

namespace {

constexpr std::uint16_t kAnywhere = only(Way::freeway) | only(Way::paved) | only(Way::street) | only(Way::boulevard);
constexpr std::uint16_t kRough = kAnywhere | only(Way::dirt);

const CarPlan kSmallVan{4.3, 1.84, 1.82, 0.26, 0.9, 1.08, 1.5, 0.8, -2.1, -2.1, 1.35, -1.25, 0.66, {{0.12, 0.85}}, 0.05, 0.94, false};

// Two doors at the back that stand wide open, and the dark hold behind them.
std::vector<std::uint16_t> open_rear_doors(Depot& depot, const CarPlan& p, std::initializer_list<Paint> paints) {
    std::vector<std::uint16_t> out;
    const double back = -p.length / 2, half = p.width / 2, leaf = half - 0.08;
    Depot::in_colours(paints, [&](std::string_view paint) {
        Shape s(std::format("open rear doors {}", paint));
        s.wide(kBlack, p.width - 0.2, p.sill + 0.2, p.height - 0.12, back - 0.055, back + 0.1);
        s.pair(paint, half - 0.02, half + 0.05, p.sill + 0.16, p.height - 0.1, back - leaf, back - 0.02);
        s.box("bookshelf", -0.7, 0.1, p.sill + 0.2, p.sill + 0.9, back - 0.075, back + 0.1);
        out.push_back(depot.add(s.done()));
    });
    return out;
}

void rear_doors(Shape& s, const CarPlan& p) { s.wide(kBlack, 0.03, p.sill + 0.3, p.height - 0.1, -p.length / 2 - 0.035, -p.length / 2 + 0.1); }

void delivery_vans(Depot& depot) {
    static constexpr std::initializer_list<Paint> kTrade{{"white_concrete", 6}, {"yellow_terracotta", 1}, {"light_blue_terracotta", 1}, {"gray_concrete", 1}, {"blue_concrete", 1}};
    VehicleKind van = car_kind(depot, "van", van_plan(), 15, kAnywhere, depot.painted([](std::string_view paint) {
        Shape s = car_shape("van", van_plan(), paint);
        rear_doors(s, van_plan());
        s.wide(kDark, van_plan().width + 0.015, 1.12, 1.17, -2.4, 0.5);  // the rail of the sliding door
        return s.done();
    }, kTrade));
    van.seats = rows_of_seats(0.85, 2.0, 0.95, 1, 1);
    van.open_doors = open_rear_doors(depot, van_plan(), kTrade);
    depot.kind(std::move(van));

    static constexpr std::initializer_list<Paint> kSmallTrade{{"white_concrete", 4}, {"red_concrete", 1}, {"clay", 2}, {"green_concrete", 1}};
    VehicleKind small = car_kind(depot, "small van", kSmallVan, 15, kAnywhere, depot.painted([](std::string_view paint) {
        Shape s = car_shape("small van", kSmallVan, paint);
        rear_doors(s, kSmallVan);
        return s.done();
    }, kSmallTrade));
    small.seats = rows_of_seats(0.58, 1.8, 0.4, 1, 1);
    small.open_doors = open_rear_doors(depot, kSmallVan, kSmallTrade);
    depot.kind(std::move(small));

    // A parcel service of no particular name.
    static constexpr std::initializer_list<Paint> kParcels{{"brown_concrete", 2}, {"yellow_concrete", 2}, {"white_concrete", 3}};
    VehicleKind high = car_kind(depot, "delivery van", high_van_plan(), 14, kAnywhere, depot.painted([](std::string_view paint) {
        Shape s = car_shape("delivery van", high_van_plan(), paint);
        rear_doors(s, high_van_plan());
        const std::string_view sign = paint == "white_concrete" ? "orange_concrete" : paint == "yellow_concrete" ? "red_concrete" : "gold_block";
        s.wide(sign, high_van_plan().width + 0.015, 1.65, 2.1, -2.3, 0.3).slope(sign, 0, high_van_plan().width + 0.025, {-2.0, 1.3}, {-0.6, 2.4}, 0.28);
        return s.done();
    }, kParcels));
    high.seats = rows_of_seats(1.0, 2.0, 1.2, 1, 1);
    high.open_doors = open_rear_doors(depot, high_van_plan(), kParcels);
    depot.kind(std::move(high));
}

void passenger_vans(Depot& depot) {
    CarPlan p = van_plan();
    p.windows = {{-2.45, -1.65}, {-1.55, -0.5}, {-0.4, 0.62}, {0.72, 1.5}};
    p.door_line = 0.67;
    depot.kind(car_kind(depot, "passenger van", p, 15, kAnywhere, depot.painted([&](std::string_view paint) { return car_shape("passenger van", p, paint).done(); },
                                                                               {{"white_concrete", 3}, {"clay", 2}, {"gray_concrete", 2}, {"blue_concrete", 1}, {"red_terracotta", 1}})));

    // Round-eyed and in two colours, with a bed on the roof.
    CarPlan c{4.6, 1.92, 2.05, 0.3, 1.08, 1.14, 2.22, 1.9, -2.24, -2.24, 1.4, -1.35, 0.68, {{-2.1, -1.15}, {-1.05, -0.05}, {0.05, 0.9}, {1.0, 1.85}}, 0.95, 0.96, true, "white_concrete", kBright, kBright};
    VehicleKind camper = car_kind(depot, "camper van", c, 12, kAnywhere, depot.painted([&](std::string_view paint) {
        Shape s = car_shape("camper van", c, paint);
        s.wide("white_concrete", 1.5, 2.04, 2.22, -1.7, 0.8).wide(paint, 1.3, 2.2, 2.27, -1.6, 0.7);
        return s.done();
    }, {{"light_blue_concrete", 2}, {"orange_concrete", 1}, {"lime_terracotta", 1}, {"red_terracotta", 1}}));
    camper.height = 2.27;
    depot.kind(std::move(camper));

    // A living room on wheels: the bed reaches out over the cab.
    CarPlan m{6.8, 2.0, 2.3, 0.32, 1.02, 1.28, 2.9, 2.15, 1.0, 1.0, 2.4, -1.9, 0.74, {{1.45, 2.2}}, 1.35, 0.95, false, {}, kDark, kSteel};
    VehicleKind home = car_kind(depot, "motorhome", m, 13, kAnywhere, depot.painted([&](std::string_view stripe) {
        Shape s = car_shape("motorhome", m, "white_concrete");
        s.wide("white_concrete", 2.3, 0.5, 3.0, -3.38, 1.2).wide("white_concrete", 2.28, 2.3, 2.98, 1.1, 2.65);
        s.wide(stripe, 2.33, 1.1, 1.3, -3.3, 1.1).wide(kGlass, 2.33, 1.6, 2.2, -2.9, -1.7).wide(kGlass, 2.33, 1.6, 2.2, -0.2, 0.7);
        s.wide(kGlass, 1.2, 2.45, 2.8, 2.5, 2.67).box(kDark, -1.17, -1.0, 0.6, 2.4, -1.3, -0.5);
        s.wide(kSteel, 0.8, 2.98, 3.12, -1.6, -0.8).wide(kGlass, 1.2, 1.7, 2.3, -3.4, -3.2);
        s.wide(kTail, 2.2, 0.7, 0.86, -3.42, -3.3).wide("white_concrete", 1.4, 0.68, 0.88, -3.435, -3.3);
        return s.done();
    }, {{"light_blue_concrete"}, {"brown_terracotta"}, {"green_concrete"}}));
    home.width = 2.36;
    home.height = 3.12;
    home.seats = rows_of_seats(0.95, 2.0, 1.6, 1, 1);
    depot.kind(std::move(home));
}

// The hatch is on the pavement's side, with an awning over it.
void mobile_shops(Depot& depot) {
    VehicleKind ice = car_kind(depot, "ice cream van", van_plan(), 9, only(Way::street) | only(Way::boulevard), depot.painted([](std::string_view paint) {
        Shape s = car_shape("ice cream van", van_plan(), "white_concrete");
        s.wide(paint, van_plan().width + 0.02, 0.6, 1.0, -2.5, 1.3);
        s.box(kGlass, -1.03, -0.9, 1.3, 1.95, -1.9, 0.1);
        // The cone on the roof, with two scoops.
        s.tipped("smooth_sandstone", 0, 2.42, -0.5, 0.26, 0.5, 0.26, 0).facing("pink_wool", 0, 2.85, -0.5, 0.5, 0.42, 0.5, 45).facing("white_wool", 0, 3.15, -0.5, 0.36, 0.26, 0.36, 20);
        return s.done();
    }, {{"pink_concrete"}, {"light_blue_concrete"}}));
    ice.height = 3.28;
    ice.seats = rows_of_seats(0.85, 2.0, 0.95, 1, 1);
    Shape awning("open ice cream hatch");
    awning.box("smooth_quartz", -1.3, -1.0, 1.24, 1.3, -1.9, 0.1).box("pink_wool", -1.07, -0.98, 1.3, 1.95, -1.88, 0.08);
    for (int i = 0; i < 4; ++i) {
        awning.leaning(i % 2 == 0 ? "red_wool" : "white_wool", -1.42, 1.92, -1.65 + i * 0.5, 0.9, 0.05, 0.5, 20);
    }
    ice.open_doors = {depot.add(awning.done())};
    ice.open_doors.resize(ice.looks.size(), ice.open_doors.front());
    depot.kind(std::move(ice));

    CarPlan t = high_van_plan();
    t.length = 6.4;
    t.roof_back = t.tail = -3.15;
    VehicleKind food = car_kind(depot, "food truck", t, 11, only(Way::street) | only(Way::boulevard), depot.painted([&](std::string_view paint) {
        Shape s = car_shape("food truck", t, paint);
        s.wide("white_concrete", t.width + 0.02, 1.0, 1.16, -3.0, 1.2);
        s.box(kGlass, -1.045, -0.9, 1.36, 2.2, -2.4, 0.4);
        s.wide(kSteel, 0.7, 2.64, 2.95, -2.3, -1.6).box(kDark, 0.3, 0.55, 2.64, 3.25, -0.5, -0.25);
        return s.done();
    }, {{"red_terracotta"}, {"cyan_concrete"}, {"yellow_terracotta"}}));
    food.height = 3.25;
    food.seats = rows_of_seats(1.0, 2.0, 1.2, 1, 1);
    Shape hatch("open food hatch");
    hatch.box("smooth_quartz", -1.36, -1.0, 1.28, 1.36, -2.4, 0.4).box("orange_wool", -1.075, -0.98, 1.36, 2.2, -2.38, 0.38);
    hatch.leaning(kSteel, -1.5, 2.34, -1.0, 1.0, 0.06, 2.8, -14);
    hatch.box("barrel[facing=up]", -1.32, -1.1, 1.36, 1.6, -0.1, 0.12).box("melon", -1.32, -1.08, 1.36, 1.6, -2.2, -1.96).box("hay_block", -1.32, -1.08, 1.36, 1.52, -1.4, -1.0);
    food.open_doors = {depot.add(hatch.done())};
    food.open_doors.resize(food.looks.size(), food.open_doors.front());
    depot.kind(std::move(food));
}

// The cabin of a pickup stands on its front half; behind it lies an open bed.
Model pickup(std::string_view paint, std::string_view load, bool double_cab) {
    const double l = double_cab ? 5.3 : 4.9, wall = double_cab ? -0.95 : -0.35;
    const CarPlan p{l, 1.98, 1.82, 0.44, 1.02, 1.14, 1.25, 0.65, wall, wall, l / 2 - 0.95, -l / 2 + 1.05, 0.84, double_cab ? std::vector<std::pair<double, double>>{{-0.85, -0.2}, {-0.1, 0.7}} : std::vector<std::pair<double, double>>{{-0.25, 0.7}}, -0.15, 0.9};
    Shape s = car_shape(double_cab ? "double cab pickup" : "pickup", p, paint);
    // Laid over the body, the bed's floor seems lower than its sides.
    const double back = -l / 2;
    s.wide(kBlack, 1.7, 1.0, 1.15, back + 0.1, wall - 0.06);
    if (!load.empty()) {
        s.wide(load, 1.2, 1.12, 1.62, back + 0.35, back + 1.45);
    } else {
        s.wide(kDark, 1.76, 1.8, 1.88, wall - 0.12, wall - 0.04).pair(kDark, 0.82, 0.9, 1.1, 1.88, wall - 0.12, wall - 0.04);
    }
    return s.done();
}

void pickups(Depot& depot) {
    for (const bool double_cab : {false, true}) {
        const double l = double_cab ? 5.3 : 4.9;
        VehicleKind kind{double_cab ? "double cab pickup" : "pickup", l + 0.1, 2.06, 1.88, 2 * (l / 2 - 1), 15, 0, kRough, {}};
        if (double_cab) {
            kind.looks = {depot.add(pickup("gray_concrete", "", true)), depot.add(pickup("white_concrete", "", true)), depot.add(pickup("red_concrete", "barrel", true)), depot.add(pickup("blue_terracotta", "", true))};
        } else {
            kind.looks = {depot.add(pickup("red_terracotta", "hay_block", false)), depot.add(pickup("white_concrete", "bricks", false)), depot.add(pickup("green_concrete", "oak_log[axis=z]", false)), depot.add(pickup("clay", "", false))};
        }
        kind.seats = rows_of_seats(0.58, 1.98, 0.3, 0.8, double_cab ? 2 : 1);
        const double half = 0.99;
        depot.lamps(kind.shows, {half - 0.41, half - 0.05, 0.81, 0.97, l / 2, half - 0.41, half - 0.05, 0.9, 1.06, -l / 2});
        depot.steering(kind.shows, half - 0.08, l / 2 - 0.95, 0.26, 0.84);
        depot.kind(std::move(kind));
    }
}

}  // namespace

void add_vans(Depot& depot) {
    delivery_vans(depot);
    passenger_vans(depot);
    mobile_shops(depot);
    pickups(depot);
}
