// Police, ambulances and the fire brigade, all of an invented country. Their blue lamps are dark until they flash.
#include <array>
#include <format>

#include "life/vehicle_shape.hpp"

using namespace vehicle_blocks;

namespace {

constexpr std::uint16_t kAnywhere = only(Way::freeway) | only(Way::paved) | only(Way::street) | only(Way::boulevard);
constexpr std::uint16_t kMainRoads = only(Way::freeway) | only(Way::paved) | only(Way::boulevard);
constexpr std::string_view kBlue = "blue_concrete";

// A bar of lamps across the roof, and what makes it flash.
struct LightBar {
    double y, z, half = 0.62, height = 0.14, length = 0.24;
};
void add_bar(Shape& s, const LightBar& b) {
    s.wide(kBlue, 2 * b.half, b.y, b.y + b.height, b.z - b.length / 2, b.z + b.length / 2);
    s.wide(kWhite, 0.24, b.y, b.y + b.height + 0.01, b.z - b.length / 2 - 0.01, b.z + b.length / 2 + 0.01);
}
void flash(Depot& depot, VehicleKind& kind, const LightBar& b) {
    depot.flashing(kind.shows, kShiningBlue, 0.14, b.half, b.y, b.y + b.height, b.z - b.length / 2, b.z + b.length / 2);
    kind.height = b.y + b.height + 0.02;
}

// Along the sides of a car, below the windows: a band, and squares on it.
void band(Shape& s, double width, double y0, double y1, double back, double front, std::string_view colour, std::string_view squares) {
    s.wide(colour, width + 0.016, y0, y1, back, front);
    if (!squares.empty()) {
        const double step = (front - back) / 7;
        for (int i = 0; i < 3; ++i) {
            s.wide(squares, width + 0.032, y0 + 0.005, y1 - 0.005, back + (2 * i + 1) * step, back + (2 * i + 2) * step);
        }
    }
}

// Two rows of blue and white checks. The car is white, so only the blue ones are parts.
void checks(Shape& s, double width, double y0, double y1, double back, double front, int columns) {
    const double middle = (y0 + y1) / 2, step = (front - back) / columns;
    for (int i = 0; i < columns; ++i) {
        s.wide(kBlue, width + 0.016, i % 2 == 0 ? y0 : middle, i % 2 == 0 ? middle : y1, back + i * step, back + (i + 1) * step);
    }
}

void police(Depot& depot) {
    const LightBar bar{1.52, 0.05};
    VehicleKind car = car_kind(depot, "police car", saloon_plan(), 18, kAnywhere, depot.painted([&](std::string_view) {
        Shape s = car_shape("police car", saloon_plan(), "white_concrete");
        checks(s, saloon_plan().width, 0.48, 0.78, -2.1, 1.65, 13);
        add_bar(s, bar);
        return s.done();
    }, {{"white_concrete"}}));
    flash(depot, car, bar);
    depot.kind(std::move(car));

    const LightBar high{2.2, 1.1, 0.75};
    CarPlan van_with_windows = van_plan();
    van_with_windows.windows = {{-1.7, -0.4}, {0.72, 1.5}};
    VehicleKind van = car_kind(depot, "police van", van_with_windows, 16, kAnywhere, depot.painted([&](std::string_view) {
        Shape s = car_shape("police van", van_with_windows, "white_concrete");
        checks(s, van_with_windows.width, 0.74, 1.1, -2.6, 2.0, 13);
        add_bar(s, high);
        s.pair(kDark, 0.84, 0.9, 2.18, 2.3, -2.3, 0.6);
        return s.done();
    }, {{"white_concrete"}}));
    van.seats = rows_of_seats(0.85, 2.0, 0.95, 1.1, 3);
    flash(depot, van, high);
    depot.kind(std::move(van));
}

void ambulances(Depot& depot) {
    const LightBar bar{2.65, 1.45, 0.8, 0.16, 0.3};
    const CarPlan& p = high_van_plan();
    VehicleKind van = car_kind(depot, "ambulance", p, 17, kAnywhere, depot.painted([&](std::string_view paint) {
        Shape s = car_shape("ambulance", p, paint);
        band(s, p.width, 0.82, 1.06, -2.9, 2.2, "red_concrete", "");
        s.wide("green_concrete", p.width + 0.02, 1.62, 1.8, -1.35, -0.75).wide("green_concrete", p.width + 0.03, 1.4, 2.02, -1.14, -0.96);  // a cross at each side
        s.wide(kGlass, 1.3, 1.6, 2.1, -2.98, -2.9).wide(paint, 0.04, 1.5, 2.2, -3.0, -2.9);
        add_bar(s, bar);
        return s.done();
    }, {{"white_concrete"}, {"yellow_concrete"}}));
    van.seats = rows_of_seats(1.0, 2.0, 1.2, 1.6, 2);
    flash(depot, van, bar);
    Shape open("open ambulance doors");
    open.wide(kBlack, p.width - 0.2, 0.55, 2.5, -3.06, -2.9).wide("white_concrete", 0.7, 0.75, 0.9, -3.1, -2.93).wide("red_wool", 0.6, 0.9, 1.0, -3.12, -2.96);
    open.pair("white_concrete", 1.0, 1.07, 0.5, 2.5, -3.95, -2.99);
    van.open_doors.assign(van.looks.size(), depot.add(open.done()));
    depot.kind(std::move(van));

    // The older kind: a box behind the cab of a van.
    CarPlan c = van_plan();
    c.length = 6.2;
    c.cowl = 2.65;
    c.roof_front = 1.95;
    c.roof_back = c.tail = 1.0;
    c.front_axle = 2.2;
    c.back_axle = -1.75;
    c.windows = {{1.2, 2.0}};
    c.door_line = 1.1;
    c.rear_window = false;
    const LightBar front{2.9, 0.95, 0.9, 0.16, 0.3};
    VehicleKind box = car_kind(depot, "box ambulance", c, 16, kAnywhere, depot.painted([&](std::string_view paint) {
        Shape s = car_shape("box ambulance", c, paint);
        s.wide(paint, 2.24, 0.62, 2.9, -3.08, 1.12);
        s.wide("red_concrete", 2.256, 1.1, 1.34, -3.0, 1.1).wide("blue_concrete", 2.262, 1.8, 2.0, -1.4, -0.7).wide("blue_concrete", 2.274, 1.56, 2.24, -1.15, -0.95);
        s.wide(kGlass, 1.3, 1.7, 2.3, -3.095, -3.0).wide(paint, 0.05, 1.6, 2.4, -3.11, -3.0);
        s.wide(kTail, 2.1, 0.72, 0.9, -3.12, -3.0).wide(paint, 1.3, 0.7, 0.92, -3.135, -3.0);
        add_bar(s, front);
        return s.done();
    }, {{"white_concrete"}}));
    box.width = 2.29;
    box.seats = rows_of_seats(0.85, 2.0, 1.5, 1.6, 2);
    flash(depot, box, front);
    depot.kind(std::move(box));

    const LightBar low{1.52, 0.0};
    VehicleKind doctor = car_kind(depot, "doctor's car", estate_plan(), 18, kAnywhere, depot.painted([&](std::string_view paint) {
        Shape s = car_shape("doctor's car", estate_plan(), paint);
        band(s, estate_plan().width, 0.52, 0.74, -2.2, 1.1, "yellow_concrete", "green_concrete");
        add_bar(s, low);
        return s.done();
    }, {{"white_concrete"}}));
    flash(depot, doctor, low);
    depot.kind(std::move(doctor));
}

constexpr CabPlan kFireCab{2.46, 0.5, 2.7, 1.6, 4.0};

void fire_body(Shape& s, double back, double front, double top) {
    s.wide("red_concrete", 2.44, 0.55, top, back, front);
    s.wide(kWhite, 2.456, 1.0, 1.16, back + 0.05, 3.9);
    s.wide("yellow_concrete", 2.462, 1.16, 1.22, back + 0.05, front);
    s.wide(kTail, 2.3, 0.62, 0.8, back - 0.02, back + 0.1).wide("red_concrete", 1.5, 0.6, 0.82, back - 0.035, back + 0.1);
}

void fire_brigade(Depot& depot) {
    const LightBar bar{2.7, 3.2, 0.95, 0.18, 0.34};
    {
        Shape s("fire engine");
        add_cab(s, kFireCab, "red_concrete");
        fire_body(s, -4.0, 1.5, 2.5);
        for (const double z : {-2.9, -1.4, 0.1}) {
            s.wide(kSteel, 2.47, 1.3, 2.25, z, z + 1.3);  // shutters over the tools
        }
        s.pair(kBright, 0.26, 0.34, 2.62, 2.72, -4.2, 1.4);
        for (int i = 0; i < 4; ++i) {
            s.wide(kBright, 0.6, 2.64, 2.7, -3.6 + i * 1.35, -3.5 + i * 1.35);
        }
        s.wide("red_concrete", 0.9, 2.5, 2.62, -3.2, -2.9);
        add_bar(s, bar);
        s.axle(2.7, 2.5, 0.98, kWhite).axle(-2.3, 2.5, 0.98, kWhite);
        VehicleKind engine{"fire engine", 8.2, 2.54, 2.9, 5.0, 15, 0, kMainRoads, {depot.add(s.done())}};
        engine.seats = rows_of_seats(1.4, 2.4, 3.1, 1.0, 2);
        depot.lamps(engine.shows, cab_lamps(kFireCab, -4.0, 0.62));
        depot.steering(engine.shows, 1.07, 2.7, 0.34, 0.98);
        flash(depot, engine, bar);
        Shape open("open shutters");
        open.wide(kBlack, 2.49, 1.32, 2.2, -2.88, -1.62).wide(kBlack, 2.49, 1.32, 2.2, -1.38, -0.12);
        open.wide("yellow_wool", 2.51, 1.36, 1.7, -2.7, -2.3).wide("light_gray_wool", 2.51, 1.36, 1.6, -2.1, -1.75).wide("red_wool", 2.51, 1.36, 1.9, -1.2, -0.95).wide("yellow_wool", 2.51, 1.36, 1.62, -0.7, -0.3);
        engine.open_doors = {depot.add(open.done())};
        depot.kind(std::move(engine));
    }
    {
        // The ladder lies along the whole vehicle, with its cage ahead of the cab.
        Shape s("ladder engine");
        const LightBar low{2.7, 2.2, 0.95, 0.18, 0.3};
        add_cab(s, kFireCab, "red_concrete");
        fire_body(s, -4.0, 1.5, 1.7);
        s.wide(kSteel, 2.47, 1.26, 1.6, -3.4, 1.2);
        s.post("gray_concrete", 0, -2.6, 1.5, 1.7, 2.3);
        s.pair(kBright, 0.42, 0.52, 2.95, 3.2, -3.9, 4.0).pair(kSteel, 0.28, 0.36, 3.12, 3.32, -3.4, 4.4);
        for (int i = 0; i < 6; ++i) {
            s.wide(kBright, 0.86, 3.04, 3.1, -3.3 + i * 1.35, -3.2 + i * 1.35);
        }
        s.wide("red_concrete", 0.9, 2.3, 2.95, -3.3, -1.9);
        s.wide(kWhite, 1.3, 2.86, 3.5, 4.3, 4.95).wide(kBlack, 1.1, 3.4, 3.52, 4.4, 4.85);
        add_bar(s, low);
        s.axle(2.7, 2.5, 0.98, kWhite).axle(-2.3, 2.5, 0.98, kWhite);
        VehicleKind ladder{"ladder engine", 9.05, 2.54, 3.55, 5.0, 14, 0, kMainRoads, {depot.add(s.done())}};
        ladder.seats = rows_of_seats(1.4, 2.4, 3.1, 1, 1);
        depot.lamps(ladder.shows, cab_lamps(kFireCab, -4.0, 0.62));
        depot.steering(ladder.shows, 1.07, 2.7, 0.34, 0.98);
        flash(depot, ladder, low);
        ladder.height = 3.55;
        ladder.middle = 0.46;
        depot.kind(std::move(ladder));
    }
    {
        // The tanker of a country brigade: water, hoses, and a frame that shelters its crew on the deck.
        const CabPlan crew_cab{2.4, 0.6, 2.6, 1.0, 3.45};
        const LightBar on_cab{2.6, 2.6, 0.9, 0.18, 0.3};
        Shape s("country fire tanker");
        add_cab(s, crew_cab, "red_concrete");
        s.wide("red_concrete", 2.38, 0.7, 1.55, -3.42, 0.95).wide(kWhite, 2.396, 1.02, 1.18, -3.38, 3.35).wide("lime_concrete", 2.402, 0.9, 1.0, -3.38, 0.9);
        s.wide(kSteel, 2.41, 1.22, 1.5, -0.9, 0.7).wide("red_concrete", 1.7, 1.5, 2.3, -1.9, 0.6).wide(kWhite, 1.716, 1.8, 1.95, -1.85, 0.55);
        s.pair(kDark, 1.06, 1.16, 1.5, 2.72, -3.38, -3.28).pair(kDark, 1.06, 1.16, 1.5, 2.72, 0.75, 0.85).pair(kDark, 1.06, 1.16, 2.64, 2.72, -3.38, 0.85).wide(kDark, 2.3, 2.64, 2.72, -3.39, -3.29);
        s.disc("yellow_concrete", 0.6, 1.95, -2.6, 0.4, 0.8).disc("yellow_concrete", -0.6, 1.95, -2.6, 0.4, 0.8);  // hose reels
        s.wide(kTail, 2.2, 0.76, 0.94, -3.44, -3.3).wide("red_concrete", 1.4, 0.74, 0.96, -3.455, -3.3);
        add_bar(s, on_cab);
        s.axle(2.35, 2.44, 1.06, kWhite).axle(-1.95, 2.44, 1.06, kWhite);
        VehicleKind tanker{"country fire tanker", 7.0, 2.5, 2.9, 4.3, 15, 0, kAnywhere | only(Way::dirt), {depot.add(s.done())}};
        tanker.seats = rows_of_seats(1.35, 2.3, 2.7, 1.0, 2);
        depot.lamps(tanker.shows, cab_lamps(crew_cab, -3.44, 0.76));
        depot.steering(tanker.shows, 1.05, 2.35, 0.32, 1.06);
        flash(depot, tanker, on_cab);
        depot.kind(std::move(tanker));
    }
    const LightBar low{1.84, 0.2};
    VehicleKind chief = car_kind(depot, "fire chief's car", suv_plan(), 17, kAnywhere, depot.painted([&](std::string_view paint) {
        Shape s = car_shape("fire chief's car", suv_plan(), paint);
        band(s, suv_plan().width, 0.72, 0.92, -2.2, 1.2, "yellow_concrete", "white_concrete");
        add_bar(s, low);
        return s.done();
    }, {{"red_concrete"}}));
    flash(depot, chief, low);
    depot.kind(std::move(chief));
}

}  // namespace

void add_services(Depot& depot) {
    police(depot);
    ambulances(depot);
    fire_brigade(depot);
}
