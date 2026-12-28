// Buses. One can look into them, so they have a floor and seats; their doors are on the right.
#include <format>
#include <vector>

#include "life/vehicle_shape.hpp"

using namespace vehicle_blocks;

namespace {

constexpr std::uint16_t kMainRoads = only(Way::freeway) | only(Way::paved) | only(Way::boulevard);
constexpr double kWide = 2.5;

struct Door {
    double from, to;
};

struct BusPlan {
    double length;
    double belt, eaves, top;              // the windows' lower and upper edge, and the roof
    std::vector<Door> doors;
    std::vector<double> pillars;
    double front_axle, back_axle;
    double wheel = 0.96;
};

constexpr double kDoorFoot = 0.36;

// The seats' backs show above the lower edge of the windows.
void seats_inside(Shape& s, std::string_view cloth, double floor, double from, double to, double every) {
    for (double z = from; z < to; z += every) {
        s.wide(cloth, 2.1, floor, floor + 0.62, z, z + 0.14);
    }
}

Shape bus_body(const std::string& name, const BusPlan& p, std::string_view paint, std::string_view roof, std::string_view cloth, double front, double back, bool driven = true) {
    Shape s(name + " " + std::string(paint));
    s.wide(paint, kWide, 0.3, p.belt, back, front);
    s.wide(kClear, kWide - 0.05, p.belt, p.eaves, back + 0.03, front - 0.02);
    s.wide(roof, kWide, p.eaves, p.top, back, front);
    seats_inside(s, cloth, p.belt, back + 0.7, front - 2.2, (front - back - 2.9) / 5);
    for (const double z : p.pillars) {
        s.wide(paint, kWide - 0.02, p.belt - 0.02, p.eaves + 0.02, z - 0.07, z + 0.07);
    }
    // The driver, as far as one can tell from outside.
    if (driven) {
        s.box("blue_terracotta", 0.42, 0.88, p.belt, p.belt + 0.42, front - 0.95, front - 0.7).box("brown_terracotta", 0.52, 0.78, p.belt + 0.42, p.belt + 0.7, front - 0.95, front - 0.7);
    }
    for (const Door& d : p.doors) {
        s.box(kGlass, -kWide / 2 - 0.015, -kWide / 2 + 0.05, kDoorFoot, p.eaves - 0.08, d.from, d.to);
        s.box(kSteel, -kWide / 2 - 0.03, -kWide / 2 + 0.03, kDoorFoot + 0.02, p.eaves - 0.08, (d.from + d.to) / 2 - 0.03, (d.from + d.to) / 2 + 0.03);
    }
    return s;
}

void bus_front(Shape& s, const BusPlan& p, double front, std::string_view paint) {
    s.wide(kDark, kWide + 0.02, 0.28, 0.44, front - 0.8, front + 0.04);
    s.wide(kLamp, kWide - 0.1, 0.6, 0.78, front - 0.1, front + 0.015).wide(paint, kWide - 0.96, 0.58, 0.8, front - 0.1, front + 0.03);
    s.wide(kBlack, kWide - 0.3, p.eaves + 0.05, p.eaves + 0.33, front - 0.1, front + 0.015);
    s.wide("orange_wool", 1.5, p.eaves + 0.1, p.eaves + 0.27, front - 0.1, front + 0.03);  // where it goes
    s.pair(kBlack, kWide / 2 - 0.04, kWide / 2 + 0.23, p.eaves - 0.6, p.eaves - 0.05, front - 0.06, front + 0.05);
}

void bus_back(Shape& s, double back, std::string_view paint) {
    s.wide(kTail, kWide - 0.1, 0.72, 0.94, back - 0.015, back + 0.1).wide(paint, kWide - 0.96, 0.7, 0.96, back - 0.03, back + 0.1);
}

// The city's own buses are silver, with orange at the front and the back.
constexpr std::string_view kSilver = "light_gray_concrete", kOrange = "orange_concrete";
constexpr std::string_view silver_or(std::string_view paint) { return paint == kSilver ? kOrange : paint; }
void in_orange(Shape& s, const BusPlan& p, double front, double back) {
    if (front < 8) {
        s.wide(kOrange, kWide + 0.01, 0.44, p.belt, front - 0.85, front + 0.01);
    }
    if (back > -8) {
        s.wide(kOrange, kWide + 0.01, 0.31, p.belt, back - 0.01, back + 1.4).slope(kOrange, 0, kWide + 0.02, {back + 1.2, 0.36}, {back + 2.0, p.belt}, 0.4);
    }
}

LampPlan bus_lamps(double front, double back) {
    const double half = kWide / 2;
    return {half - 0.48, half - 0.05, 0.6, 0.78, front, half - 0.48, half - 0.05, 0.72, 0.94, back};
}

// Both leaves folded out against the side, and the dark entrance between them.
std::uint16_t open_bus_doors(Depot& depot, const std::vector<Door>& doors, double height) {
    Shape s("open bus doors");
    const double side = -kWide / 2;
    for (const Door& d : doors) {
        s.box(kDark, side - 0.045, side + 0.1, kDoorFoot - 0.01, height + 0.01, d.from, d.to);
        s.box("yellow_concrete", side - 0.06, side + 0.08, kDoorFoot - 0.03, kDoorFoot + 0.05, d.from - 0.02, d.to + 0.02);
        for (const double z : {d.from, d.to}) {
            s.box(kClear, side - 0.42, side - 0.05, kDoorFoot + 0.04, height, z - 0.03, z + 0.03);
        }
    }
    return depot.add(s.done());
}

std::vector<VehicleSeat> bus_seats(double cushion, double front, double from, double to, double every) {
    std::vector<VehicleSeat> seats{{0.65, cushion + 0.1, front}};
    for (double z = to; z > from; z -= every) {
        for (const double x : {0.85, 0.35, -0.4, -0.88}) {
            seats.push_back({x, cushion, z});
        }
    }
    return seats;
}

VehicleKind bus_kind(Depot& depot, std::string name, const BusPlan& p, double speed, std::uint16_t ways, std::vector<std::uint16_t> looks) {
    const double half = p.length / 2;
    VehicleKind kind{std::move(name), p.length + 0.1, kWide + 0.04, p.top, p.front_axle - p.back_axle, speed, 0, ways, std::move(looks)};
    kind.height += 0.17;  // with what stands on the roof
    kind.seats = bus_seats(p.belt - 0.35, half - 0.75, -half + 0.9, half - 2.3, 1.2);
    depot.lamps(kind.shows, bus_lamps(half, -half));
    depot.steering(kind.shows, kWide / 2 - 0.17, p.front_axle, 0.34, p.wheel);
    kind.open_doors.assign(kind.looks.size(), open_bus_doors(depot, p.doors, p.eaves - 0.08));
    return kind;
}

void wheels(Shape& s, const BusPlan& p) { s.axle(p.front_axle, kWide + 0.04, p.wheel).axle(p.back_axle, kWide + 0.04, p.wheel); }

void city_buses(Depot& depot) {
    const BusPlan p{10, 1.1, 2.4, 2.95, {{3.25, 4.45}, {-0.75, 0.55}}, {-3.2, -1.3, 1.1, 3.0}, 2.55, -3.0};
    depot.kind(bus_kind(depot, "bus", p, 12, kMainRoads, depot.painted([&](std::string_view paint) {
        Shape s = bus_body("bus", p, paint, "white_concrete", "blue_wool", 5, -5);
        if (paint == kSilver) {
            in_orange(s, p, 5, -5);
        }
        bus_front(s, p, 5, silver_or(paint));
        bus_back(s, -5, silver_or(paint));
        s.wide(kSteel, 1.7, 2.94, 3.12, -4.2, -1.6);
        wheels(s, p);
        return s.done();
    }, {{kSilver, 5}, {"red_concrete", 1}, {"green_concrete", 1}, {"blue_concrete", 1}})));

    // Two halves that turn against each other, with bellows between them.
    BusPlan front{8.4, 1.1, 2.4, 2.95, {{2.45, 3.65}, {-1.6, -0.3}}, {-2.6, 0.2, 2.2}, 1.8, -3.0};
    const BusPlan rear{7.2, 1.1, 2.4, 2.95, {{0.4, 1.7}}, {-1.6, 0.2, 2.0}, 0, -1.5};
    VehicleKind bendy = bus_kind(depot, "articulated bus", front, 11, kMainRoads, depot.painted([&](std::string_view paint) {
        Shape s = bus_body("articulated bus", front, paint, "white_concrete", "red_wool", 4.2, -4.2);
        if (paint == kSilver) {
            in_orange(s, front, 4.2, -9);
        }
        bus_front(s, front, 4.2, silver_or(paint));
        wheels(s, front);
        return s.done();
    }, {{kSilver}, {"red_concrete"}}));
    for (const std::string_view paint : {kSilver, std::string_view("red_concrete")}) {
        Shape s = bus_body("rear of an articulated bus", rear, paint, "white_concrete", "red_wool", 3.6, -3.6, false);
        for (int i = 0; i < 3; ++i) {
            s.wide(kDark, i % 2 == 0 ? 2.3 : 2.1, 0.4, 2.85, 3.55 + i * 0.2, 3.75 + i * 0.2);
        }
        if (paint == kSilver) {
            in_orange(s, rear, 9, -3.6);
        }
        bus_back(s, -3.6, silver_or(paint));
        s.wide(kSteel, 1.7, 2.94, 3.1, -3.0, -1.2);
        s.axle(rear.back_axle, kWide + 0.04, rear.wheel);
        bendy.trailer_looks.push_back(depot.add(s.done()));
    }
    bendy.trailer_length = 7.2;
    depot.rear_lamps(bendy.trailer_shows, bus_lamps(3.6, -3.6));
    depot.kind(std::move(bendy));

    // Two rows of windows. Only the lower deck has seats one can see.
    const BusPlan d{10, 1.1, 2.15, 2.5, {{3.25, 4.45}, {-0.75, 0.55}}, {-3.2, 1.1, 3.0}, 2.55, -3.0};
    VehicleKind decker = bus_kind(depot, "double-decker bus", d, 11, only(Way::boulevard) | only(Way::paved), depot.painted([&](std::string_view paint) {
        Shape s = bus_body("double-decker bus", d, paint, paint, "blue_wool", 5, -5);
        s.wide(paint, kWide, 2.48, 2.95, -5, 5).wide(kClear, kWide - 0.05, 2.95, 3.9, -4.97, 4.98).wide(paint, kWide - 0.01, 3.9, 4.2, -5, 5);
        for (const double z : {-3.4, -1.1, 1.1, 3.4}) {
            s.wide(paint, kWide - 0.02, 2.94, 3.92, z - 0.07, z + 0.07).wide("blue_wool", 2.1, 2.95, 3.5, z - 1.2, z - 1.06);
        }
        bus_front(s, d, 5, paint);
        bus_back(s, -5, paint);
        wheels(s, d);
        return s.done();
    }, {{"red_concrete", 2}, {"green_terracotta", 1}}));
    decker.height = 4.2;
    for (double z = 3.4; z > -4.5; z -= 1.2) {
        for (const double x : {0.85, 0.35, -0.4, -0.88}) {
            decker.seats.push_back({x, 2.62, z});
        }
    }
    depot.kind(std::move(decker));
}

void other_buses(Depot& depot) {
    // A bonnet ahead of the windscreen, and black lines along yellow sides.
    const BusPlan p{9.2, 1.45, 2.3, 2.75, {{2.15, 3.0}}, {-3.3, -2.0, -0.7, 0.6, 1.9}, 3.35, -2.6};
    VehicleKind school = bus_kind(depot, "school bus", p, 12, kMainRoads, depot.painted([&](std::string_view paint) {
        Shape s = bus_body("school bus", p, paint, paint, "green_wool", 3.2, -4.6);
        s.wide(paint, 2.1, 0.5, 1.42, 3.1, 4.55).wide(kDark, 1.3, 0.62, 1.25, 4.5, 4.57).pair(kLamp, 0.7, 1.0, 0.85, 1.1, 4.5, 4.58);
        s.wide(kBlack, kWide + 0.016, 0.8, 0.86, -4.5, 3.0).wide(kBlack, kWide + 0.016, 1.12, 1.18, -4.5, 3.0);
        s.wide(kDark, 2.3, 0.4, 0.56, 4.4, 4.68).wide(kDark, kWide, 0.4, 0.56, -4.72, -4.5);
        s.wide(kBlack, 2.2, 2.35, 2.62, 3.1, 3.215).pair("red_concrete", 0.8, 1.05, 2.4, 2.58, 3.1, 3.23).wide(kBlack, kWide + 0.5, 1.6, 2.0, 3.1, 3.25);
        bus_back(s, -4.6, paint);
        s.axle(p.front_axle, 2.3, p.wheel, kBlack).axle(p.back_axle, kWide + 0.04, p.wheel, kBlack);
        return s.done();
    }, {{"yellow_concrete"}}));
    school.seats = bus_seats(p.belt - 0.35, 2.5, -3.8, 1.2, 1.1);
    LampPlan lamps = bus_lamps(4.58, -4.6);
    lamps.x0 = 0.7, lamps.x1 = 1.0, lamps.y0 = 0.85, lamps.y1 = 1.1;
    depot.lamps(school.shows, lamps);
    depot.flashing(school.shows, kShiningTail, 0.8, 1.05, 2.4, 2.58, 3.1, 3.235);
    depot.kind(std::move(school));

    const BusPlan m{6.8, 1.15, 2.15, 2.6, {{1.0, 2.0}}, {-1.9, -0.5, 0.9}, 2.35, -1.9, 0.8};
    depot.kind(bus_kind(depot, "minibus", m, 14, kMainRoads | only(Way::street), depot.painted([&](std::string_view paint) {
        Shape s = bus_body("minibus", m, paint, paint, "gray_wool", 3.4, -3.4);
        bus_front(s, m, 3.4, paint);
        bus_back(s, -3.4, paint);
        s.wide("cyan_concrete", kWide + 0.014, 0.86, 1.0, -3.3, 3.3);
        wheels(s, m);
        return s.done();
    }, {{"white_concrete", 2}, {"light_gray_concrete", 1}})));

    // High seats, dark glass and luggage below: nobody looks into a coach.
    const BusPlan c{11, 1.7, 2.85, 3.25, {{4.1, 5.0}}, {}, 3.4, -2.9, 1.0};
    VehicleKind coach = bus_kind(depot, "coach", c, 16, only(Way::freeway) | only(Way::boulevard), depot.painted([&](std::string_view paint) {
        Shape s(std::format("coach {}", paint));
        s.wide(paint, kWide, 0.3, 1.7, -5.5, 5.42).wide(kGlass, kWide - 0.03, 1.68, 2.87, -5.45, 5.1).wide(paint, kWide, 2.85, 3.25, -5.5, 4.95);
        s.slope(kGlass, 0, kWide - 0.05, {4.98, 3.2}, {5.46, 1.2}, 0.3);
        s.slope("white_concrete", 0, kWide + 0.02, {-4.6, 0.7}, {-2.6, 2.95}, 0.5).slope("white_concrete", 0, kWide + 0.03, {-3.5, 0.7}, {-1.5, 2.95}, 0.2);
        s.wide(kBlack, kWide + 0.012, 0.5, 1.1, -1.9, -1.88).wide(kBlack, kWide + 0.012, 0.5, 1.1, 0.4, 0.42);
        s.box(kGlass, -1.27, -1.15, 0.4, 2.8, 4.1, 5.0);
        s.wide(kLamp, 2.4, 0.6, 0.8, 5.3, 5.435).wide(paint, 1.5, 0.58, 0.82, 5.3, 5.45).wide(kDark, 2.55, 0.28, 0.44, -5.54, 5.48);
        s.pair(kBlack, 1.28, 1.5, 2.2, 2.8, 5.3, 5.5).pair(kBlack, 1.1, 1.35, 2.78, 2.88, 4.9, 5.45);
        bus_back(s, -5.5, paint);
        s.wide(kGlass, 2.1, 2.0, 2.7, -5.515, -5.4).wide(kSteel, 1.7, 3.24, 3.4, -3.6, -1.4);
        s.axle(3.4, 2.54, 1.0, kBright).axle(-2.9, 2.54, 1.0, kBright);
        return s.done();
    }, {{"purple_terracotta"}, {"light_blue_concrete"}, {"gray_concrete"}, {"orange_concrete"}}));
    coach.height = 3.4;
    depot.lamps(coach.shows, bus_lamps(5.43, -5.5));
    depot.kind(std::move(coach));
}

}  // namespace

void add_buses(Depot& depot) {
    city_buses(depot);
    other_buses(depot);
}
