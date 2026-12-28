// Passenger cars. All come from one plan: a body with a bonnet, and a cabin with a sloping screen at each end.
#include <algorithm>
#include <cmath>
#include <format>

#include "life/vehicle_shape.hpp"

using namespace vehicle_blocks;

namespace {

constexpr std::uint16_t kAnywhere = only(Way::freeway) | only(Way::paved) | only(Way::street) | only(Way::boulevard);
constexpr std::uint16_t kInTown = only(Way::street) | only(Way::boulevard);
constexpr std::uint16_t kRough = kAnywhere | only(Way::dirt);

constexpr double kLampWidth = 0.36, kEdge = 0.05;  // of the lamps, and from there to the vehicle's side
constexpr double kLowest = 0.06;                  // of a cushion: in a low car one nearly sits on the ground
constexpr double kHead = 1.2;                      // from a cushion to the top of a head

}  // namespace

const CarPlan& saloon_plan() {
    static const CarPlan plan{4.4, 1.86, 1.52, 0.24, 0.76, 0.93, 1.0, 0.3, -0.95, -1.65, 1.36, -1.32, 0.66, {{-0.88, -0.32}, {-0.22, 0.34}}, -0.27};
    return plan;
}
const CarPlan& estate_plan() {
    static const CarPlan plan{4.7, 1.88, 1.52, 0.24, 0.76, 0.93, 1.1, 0.4, -1.95, -2.22, 1.45, -1.4, 0.68, {{-1.85, -1.1}, {-1.0, -0.35}, {-0.25, 0.44}}, -0.3};
    return plan;
}
const CarPlan& suv_plan() {
    static const CarPlan plan{4.7, 1.98, 1.84, 0.4, 1.0, 1.16, 1.2, 0.55, -1.95, -2.25, 1.5, -1.42, 0.82, {{-1.85, -1.1}, {-1.0, -0.3}, {-0.2, 0.6}}, -0.25, 0.9};
    return plan;
}

LampPlan car_lamps(const CarPlan& p) {
    const double half = p.width / 2;
    return {half - kEdge - kLampWidth, half - kEdge, p.nose - 0.21, p.nose - 0.05, p.length / 2, half - kEdge - kLampWidth, half - kEdge, p.belt - 0.24, p.belt - 0.08, -p.length / 2};
}

Shape car_shape(const std::string& name, const CarPlan& p, std::string_view paint) {
    Shape s(name + " " + std::string(paint));
    const double w = p.width, front = p.length / 2, back = -front, cabin = w * p.cabin;
    const std::string_view roof = p.roof.empty() ? paint : p.roof;
    s.wide(paint, w, p.sill, p.nose - 0.03, back, front);
    s.wide(paint, w - 0.02, p.nose - 0.1, p.belt, back + 0.01, p.cowl);
    s.slope(paint, 0, w - 0.05, {p.cowl - 0.05, p.belt}, {front - 0.015, p.nose}, 0.14);
    s.wide(roof, cabin, p.belt - 0.05, p.height, p.roof_back, p.roof_front);
    for (const auto& [from, to] : p.windows) {
        s.wide(kGlass, cabin + 0.025, p.belt + 0.03, p.height - 0.1, from, to);
    }
    // The windscreen: dark at the sides, framed by thin pillars.
    const Shape::Line top{p.roof_front, p.height}, foot{p.cowl, p.belt};
    const double deep = std::min(0.45, (p.cowl - p.roof_front) * 0.8 + 0.1);
    s.slope(kGlass, 0, cabin - 0.02, top, foot, deep, 0, 0.03);
    s.slope(roof, 0, cabin + 0.01, top, foot, 0.09, 0.005);
    s.slope(kGlass, 0, cabin - 0.17, top, foot, 0.09, 0.02, 0.07);
    if (p.tail < p.roof_back - 0.1) {
        const Shape::Line rear_top{p.roof_back, p.height}, rear_foot{p.tail, p.belt};
        s.slope(roof, 0, cabin - 0.01, rear_foot, rear_top, std::min(0.45, (p.roof_back - p.tail) * 0.7 + 0.1));
        if (p.rear_window) {
            s.slope(kGlass, 0, cabin - 0.24, rear_foot, rear_top, 0.09, 0.015, 0.09);
        }
    } else if (p.rear_window) {
        s.wide(kGlass, cabin - 0.22, p.belt + 0.05, p.height - 0.14, p.roof_back - 0.015, p.roof_back + 0.1);
    }
    const LampPlan lamps = car_lamps(p);
    s.wide(kLamp, 2 * lamps.x1, lamps.y0, lamps.y1, front - 0.1, front + 0.015);
    s.wide(kBlack, 2 * lamps.x0 - 0.04, lamps.y0 - 0.06, lamps.y1 + 0.01, front - 0.1, front + 0.03);
    s.wide(kTail, 2 * lamps.back_x1, lamps.back_y0, lamps.back_y1, back - 0.015, back + 0.1);
    s.wide(paint, 2 * lamps.back_x0, lamps.back_y0 - 0.02, lamps.back_y1 + 0.02, back - 0.03, back + 0.1);
    s.wide(p.cladding, w + 0.02, p.sill - 0.02, p.sill + 0.14, back - 0.05, front + 0.05);
    s.wide(kWhite, 0.5, p.sill + 0.16, p.sill + 0.27, back - 0.045, front + 0.045);  // number plates
    s.wide(p.cladding, w + 0.34, p.belt + 0.02, p.belt + 0.15, p.cowl - 0.38, p.cowl - 0.28);
    if (p.door_line > back) {
        s.wide(kBlack, w + 0.012, p.sill + 0.1, p.belt - 0.06, p.door_line - 0.012, p.door_line + 0.012);
    }
    s.axle(p.front_axle, w + 0.05, p.wheel, p.hub).axle(p.back_axle, w + 0.05, p.wheel, p.hub);
    return s;
}

std::vector<VehicleSeat> rows_of_seats(double height, double width, double first_z, double every, int rows) {
    std::vector<VehicleSeat> seats;
    const double x = width * 0.22;
    for (int row = 0; row < rows; ++row) {
        seats.push_back({x, height, first_z - row * every});
        seats.push_back({-x, height, first_z - row * every});
    }
    return seats;
}

VehicleKind car_kind(Depot& depot, std::string name, const CarPlan& p, double top_speed, std::uint16_t ways, std::vector<std::uint16_t> looks) {
    VehicleKind kind{std::move(name), p.length + 0.1, p.width + 0.08, p.height, p.front_axle - p.back_axle, top_speed, 0, ways, std::move(looks)};
    const double first = p.roof_front - 0.35, room = first - p.roof_back;
    const int rows = std::max(1, 1 + static_cast<int>((room - 0.15) / 0.85));
    kind.seats = rows_of_seats(std::max(kLowest, p.height - kHead - 0.04), p.width, first, rows > 1 ? (room - 0.15) / (rows - 1) : 1, rows);
    depot.lamps(kind.shows, car_lamps(p));
    depot.steering(kind.shows, p.width / 2 - 0.08, p.front_axle, 0.26, p.wheel);
    return kind;
}

namespace {

// A door that stands open at the front seat on both sides would fill the lane, so only the pavement's side opens.
std::vector<std::uint16_t> open_car_doors(Depot& depot, const CarPlan& p, std::initializer_list<Paint> paints, double from, double to) {
    std::vector<std::uint16_t> out;
    Depot::in_colours(paints, [&](std::string_view paint) {
        Shape s(std::format("open car door {}", paint));
        const double side = p.width / 2, long_ = to - from;
        s.box(kBlack, -side - 0.03, -side + 0.1, p.sill + 0.14, p.belt + 0.02, from, to);
        const double x = -side - std::sin(1.05) * long_ / 2, z = to - std::cos(1.05) * long_ / 2;
        s.facing(paint, x, (p.sill + p.belt) / 2 + 0.05, z, 0.08, p.belt - p.sill - 0.1, long_, 60);
        s.facing(kGlass, x, (p.belt + p.height) / 2 - 0.02, z, 0.05, p.height - p.belt - 0.12, long_ - 0.16, 60);
        out.push_back(depot.add(s.done()));
    });
    return out;
}

struct Car {
    std::string name;
    CarPlan plan;
    double speed;
    std::uint16_t ways;
};

void ordinary_cars(Depot& depot) {
    static constexpr std::initializer_list<Paint> kUsual{{"white_concrete", 5}, {"clay", 4}, {"gray_concrete", 5}, {"light_gray_concrete", 3}, {"blue_concrete", 3}, {"red_concrete", 2}, {"cyan_terracotta", 2}};
    static constexpr std::initializer_list<Paint> kLively{{"white_concrete", 4}, {"light_gray_concrete", 3}, {"red_concrete", 3}, {"light_blue_concrete", 2}, {"orange_concrete", 1}, {"gray_concrete", 2}};
    static constexpr std::initializer_list<Paint> kSober{{"gray_concrete", 5}, {"clay", 3}, {"white_concrete", 2}, {"blue_terracotta", 2}};
    static constexpr std::initializer_list<Paint> kEarthy{{"white_concrete", 3}, {"gray_concrete", 3}, {"green_terracotta", 2}, {"brown_terracotta", 1}, {"clay", 2}, {"red_terracotta", 1}};

    const auto add = [&](const Car& m, std::initializer_list<Paint> paints, const auto& finish) {
        auto looks = depot.painted([&](std::string_view paint) {
            Shape s = car_shape(m.name, m.plan, paint);
            finish(s, paint);
            return s.done();
        }, paints);
        return car_kind(depot, m.name, m.plan, m.speed, m.ways, std::move(looks));
    };
    const auto plain = [](Shape&, std::string_view) {};
    const auto rails = [](const CarPlan& p) {
        return [p](Shape& s, std::string_view) { s.pair(kBlack, p.width * p.cabin / 2 - 0.12, p.width * p.cabin / 2 - 0.05, p.height - 0.02, p.height + 0.07, p.roof_back + 0.1, p.roof_front - 0.15); };
    };

    VehicleKind saloon = add({"saloon", saloon_plan(), 17, kAnywhere}, kUsual, plain);
    saloon.open_doors = open_car_doors(depot, saloon_plan(), kUsual, -0.3, 0.62);
    depot.kind(std::move(saloon));

    const CarPlan small{3.95, 1.78, 1.5, 0.23, 0.78, 0.93, 0.85, 0.25, -0.85, -1.4, 1.22, -1.15, 0.62, {{-0.78, -0.3}, {-0.2, 0.3}}, -0.25};
    depot.kind(add({"small saloon", small, 16, kAnywhere}, kLively, plain));
    const CarPlan large{4.95, 1.94, 1.52, 0.24, 0.78, 0.94, 1.0, 0.15, -1.15, -1.95, 1.55, -1.5, 0.7, {{-1.08, -0.5}, {-0.4, 0.2}}, -0.45};
    depot.kind(add({"large saloon", large, 18, kAnywhere}, kSober, [&](Shape& s, std::string_view) {
        s.wide(kBright, large.width + 0.024, 0.68, 0.71, -2.2, 1.0);  // a bright line along the side
    }));

    const CarPlan hatch{3.95, 1.8, 1.54, 0.23, 0.8, 0.95, 1.0, 0.3, -1.4, -1.85, 1.25, -1.2, 0.64, {{-1.3, -0.72}, {-0.62, -0.12}, {-0.02, 0.38}}, -0.07};
    depot.kind(add({"hatchback", hatch, 16, kAnywhere}, kLively, plain));
    const CarPlan city{3.0, 1.62, 1.58, 0.24, 0.84, 0.98, 0.95, 0.4, -1.2, -1.4, 1.02, -1.0, 0.58, {{-1.05, -0.35}, {-0.25, 0.42}}, -0.3, 0.9};
    depot.kind(add({"city car", city, 14, kAnywhere}, {{"white_concrete", 2}, {"yellow_concrete", 1}, {"lime_terracotta", 1}, {"light_blue_concrete", 2}, {"red_concrete", 2}}, plain));
    const CarPlan& estate = estate_plan();
    depot.kind(add({"estate car", estate, 17, kAnywhere}, {{"clay", 3}, {"gray_concrete", 3}, {"blue_concrete", 2}, {"green_concrete", 1}, {"white_concrete", 2}}, rails(estate)));
    const CarPlan people{4.6, 1.92, 1.78, 0.26, 0.84, 1.02, 1.5, 0.65, -1.95, -2.2, 1.5, -1.35, 0.68, {{-1.85, -1.05}, {-0.95, -0.15}, {-0.05, 0.72}}, -0.1, 0.9};
    depot.kind(add({"people carrier", people, 16, kAnywhere}, {{"light_gray_concrete", 2}, {"blue_concrete", 2}, {"white_concrete", 2}, {"brown_terracotta", 1}, {"gray_concrete", 2}}, plain));

    const CarPlan coupe{4.45, 1.88, 1.4, 0.22, 0.7, 0.88, 0.85, 0.05, -0.75, -1.85, 1.38, -1.32, 0.68, {{-0.72, 0.1}}, 0.35, 0.85};
    depot.kind(add({"coupe", coupe, 19, kAnywhere}, {{"gray_concrete", 2}, {"red_concrete", 2}, {"white_concrete", 2}, {"blue_concrete", 1}}, plain));
    const CarPlan sports{4.3, 1.98, 1.28, 0.16, 0.56, 0.8, 0.95, 0.0, -0.45, -1.75, 1.35, -1.3, 0.66, {{-0.42, 0.06}}, 0.4, 0.8, true, {}, kBlack, kBlack};
    depot.kind(add({"sports car", sports, 20, kAnywhere}, {{"red_concrete", 2}, {"yellow_concrete"}, {"purple_concrete"}, {"white_concrete"}, {"lime_concrete"}}, [&](Shape& s, std::string_view paint) {
        s.wide(paint, 1.8, 1.08, 1.14, -2.15, -1.8);
        s.pair(kBlack, 0.62, 0.7, 0.78, 1.09, -2.02, -1.92);
        s.wide(kBlack, 2.0, 0.42, 0.62, -0.85, -0.5);  // air for the engine, behind the doors
    }));

    const CarPlan limousine{6.7, 1.96, 1.52, 0.24, 0.78, 0.94, 1.85, 1.0, -2.1, -2.85, 2.4, -2.35, 0.7, {{-2.0, -1.3}, {-1.18, -0.3}, {-0.18, 1.05}}, 0.2};
    depot.kind(add({"limousine", limousine, 15, kAnywhere}, {{"gray_concrete", 2}, {"white_concrete", 1}}, [&](Shape& s, std::string_view) {
        s.wide(kBright, limousine.width + 0.024, 0.68, 0.71, -3.1, 1.8);
        s.wide(kBright, 0.05, 0.75, 0.9, 3.2, 3.24);  // a figure on the bonnet
    }));

    const CarPlan compact_suv{4.25, 1.88, 1.68, 0.36, 0.94, 1.1, 1.1, 0.45, -1.6, -2.0, 1.35, -1.28, 0.74, {{-1.5, -0.8}, {-0.7, -0.15}, {-0.05, 0.5}}, -0.1, 0.89};
    depot.kind(add({"compact suv", compact_suv, 16, kAnywhere}, {{"white_concrete", 3}, {"red_concrete", 2}, {"light_gray_concrete", 2}, {"orange_terracotta", 1}, {"gray_concrete", 3}, {"cyan_concrete", 1}}, rails(compact_suv)));
    const CarPlan& suv = suv_plan();
    depot.kind(add({"suv", suv, 16, kRough}, kEarthy, rails(suv)));
    const CarPlan large_suv{5.25, 2.06, 1.96, 0.42, 1.08, 1.24, 1.25, 0.7, -2.35, -2.5, 1.7, -1.6, 0.88, {{-2.25, -1.4}, {-1.3, -0.4}, {-0.3, 0.75}}, -0.35, 0.92};
    depot.kind(add({"large suv", large_suv, 16, kRough}, {{"gray_concrete", 4}, {"white_concrete", 3}, {"clay", 2}, {"red_terracotta", 1}}, [&](Shape& s, std::string_view paint) {
        rails(large_suv)(s, paint);
        s.wide(kBright, 0.9, 0.82, 1.05, 2.5, 2.67);
    }));
    const CarPlan off_road{4.1, 1.84, 1.98, 0.52, 1.14, 1.2, 0.75, 0.6, -1.9, -1.9, 1.32, -1.28, 0.88, {{-1.75, -0.75}, {-0.6, 0.55}}, -0.68, 0.96, true, kWhite, kBlack};
    depot.kind(add({"off-roader", off_road, 14, kRough}, {{"green_terracotta", 3}, {"smooth_sandstone", 2}, {"red_terracotta", 1}, {"gray_concrete", 1}}, [&](Shape& s, std::string_view) {
        s.tube(kTyre, 0, 1.02, -2.05, 0.74, 0.26).wide(kSteel, 0.3, 0.87, 1.17, -2.2, -2.1);  // the spare wheel
    }));

    const CarPlan old{4.5, 1.8, 1.62, 0.3, 0.86, 0.98, 0.85, 0.35, -0.8, -1.35, 1.35, -1.3, 0.7, {{-0.72, -0.2}, {-0.1, 0.38}}, -0.15, 0.84, true, "smooth_quartz", kBright, kWhite};
    depot.kind(add({"old saloon", old, 13, kAnywhere}, {{"cyan_terracotta", 1}, {"light_blue_terracotta", 1}, {"red_terracotta", 1}}, [&](Shape& s, std::string_view paint) {
        s.pair(paint, 0.72, 0.86, 0.9, 1.12, -2.24, -1.5);  // tail fins
        s.wide(kBright, 1.826, 0.72, 0.76, -2.2, 1.9);
    }));
    VehicleKind taxi = add({"taxi", saloon_plan(), 15, kInTown}, {{"yellow_concrete", 1}}, [&](Shape& s, std::string_view) {
        s.wide(kBlack, saloon_plan().width + 0.018, 0.64, 0.74, -1.9, 1.3);
        s.wide(kWhite, 0.6, 1.5, 1.68, -0.42, -0.2);
    });
    taxi.height = 1.68;
    depot.kind(std::move(taxi));
}

// No roof, so its inside and its driver are seen.
constexpr VehicleSeat kOpenSeat{0.4, 0.5, -0.4};
Model convertible(std::string_view paint, std::string_view leather) {
    Shape s(std::format("convertible {}", paint));
    const double w = 1.86;
    s.wide(paint, w, 0.24, 0.42, -2.1, 2.1);
    s.wide(paint, w - 0.01, 0.4, 0.86, -2.09, -1.15).wide(paint, w - 0.01, 0.4, 0.74, 0.55, 2.09);
    s.pair(paint, 0.79, 0.92, 0.4, 0.88, -1.2, 0.8);
    s.slope(paint, 0, w - 0.05, {0.6, 0.88}, {2.08, 0.74}, 0.14);
    s.wide(leather, 1.5, 0.4, 0.5, -1.1, 0.0).slope(leather, 0, 1.46, {-0.86, 1.06}, {-0.7, 0.5}, 0.14);
    s.wide(kBlack, 1.56, 0.6, 0.86, 0.38, 0.62);  // the dashboard
    s.slope(kClear, 0, 1.5, {0.3, 1.36}, {0.72, 0.88}, 0.04).slope(kDark, 0, 1.62, {0.26, 1.4}, {0.32, 1.33}, 0.05);
    s.tipped(kBlack, 0.4, 0.94, 0.22, 0.34, 0.34, 0.04, -25);
    s.wide(kBlack, 1.6, 0.86, 0.95, -1.5, -1.1);  // the folded roof
    s.wide(kLamp, 1.76, 0.53, 0.69, 2.0, 2.115).wide(kBlack, 1.0, 0.47, 0.7, 2.0, 2.13);
    s.wide(kTail, 1.76, 0.62, 0.78, -2.115, -2.0).wide(paint, 1.04, 0.6, 0.8, -2.13, -2.0);
    s.wide(kDark, w + 0.02, 0.22, 0.36, -2.15, 2.15);
    s.axle(1.3, w + 0.05, 0.66).axle(-1.3, w + 0.05, 0.66);
    return s.done();
}

// High wheels outside the body, a separate box for the engine, lamps on stalks.
Model vintage(std::string_view paint) {
    Shape s(std::format("vintage car {}", paint));
    s.wide(kBlack, 1.1, 0.42, 0.58, -1.9, 1.95);
    s.wide(paint, 1.3, 0.55, 1.06, -1.75, 0.55).wide(paint, 0.86, 0.55, 1.12, 0.5, 1.75);
    s.wide(paint, 1.24, 1.0, 1.84, -1.65, 0.4).wide(kBlack, 1.36, 1.8, 1.9, -1.75, 0.6);
    s.wide(kGlass, 1.27, 1.12, 1.68, -1.45, -0.7).wide(kGlass, 1.27, 1.12, 1.68, -0.55, 0.25);
    s.wide(kGlass, 1.08, 1.14, 1.72, 0.3, 0.42).wide(kGlass, 0.7, 1.3, 1.62, -1.67, -1.6);
    s.wide(kBright, 0.8, 0.56, 1.14, 1.72, 1.79);
    s.pair(kBlack, 0.52, 0.84, 0.86, 0.94, 0.75, 1.75).pair(kBlack, 0.52, 0.84, 0.86, 0.94, -1.75, -0.8).pair(kBlack, 0.6, 0.82, 0.42, 0.48, -0.85, 0.8);
    s.pair(kLamp, 0.46, 0.68, 0.98, 1.2, 1.68, 1.84).pair(kTail, 0.6, 0.72, 0.7, 0.82, -1.93, -1.72);
    s.axle(1.3, 1.62, 0.82, "smooth_sandstone", 0.6).axle(-1.3, 1.62, 0.82, "smooth_sandstone", 0.6);
    return s.done();
}

}  // namespace

void add_cars(Depot& depot) {
    ordinary_cars(depot);

    VehicleKind open{"convertible", 4.3, 1.92, 1.42, 2.6, 18, 0, kAnywhere, {}};
    for (const auto& [paint, leather] : {std::pair{"red_concrete", "smooth_sandstone"}, std::pair{"light_blue_terracotta", "white_terracotta"}, std::pair{"white_concrete", "brown_terracotta"}, std::pair{"green_terracotta", "brown_concrete"}}) {
        open.looks.push_back(depot.add(convertible(paint, leather)));
    }
    open.seat_x = kOpenSeat.x;
    open.seat_y = kOpenSeat.y;
    open.seat_z = kOpenSeat.z;
    open.seats = {kOpenSeat, {-kOpenSeat.x, kOpenSeat.y, kOpenSeat.z}};
    open.crew = {{Crew::Role::rider, dressed("")}};
    depot.lamps(open.shows, {0.52, 0.88, 0.53, 0.69, 2.1, 0.52, 0.88, 0.62, 0.78, -2.1});
    depot.steering(open.shows, 0.85, 1.3, 0.26, 0.66);
    depot.kind(std::move(open));

    VehicleKind old{"vintage car", 3.9, 1.7, 1.9, 2.6, 9, 0, only(Way::street) | only(Way::boulevard) | only(Way::paved), depot.painted(vintage, {{"green_terracotta"}, {"red_terracotta"}, {"blue_terracotta"}})};
    old.seats = rows_of_seats(0.66, 1.3, -0.05, 0.95, 2);
    depot.lamps(old.shows, {0.48, 0.66, 1.0, 1.18, 1.84, 0.6, 0.72, 0.7, 0.82, -1.93});
    depot.kind(std::move(old));
}
