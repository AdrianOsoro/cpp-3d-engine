#include "life/vehicles.hpp"

#include <cmath>
#include <format>
#include <numbers>
#include <string_view>
#include <utility>

#include "core/noise.hpp"
#include "country/atlas.hpp"
#include "life/level_crossings.hpp"
#include "life/places.hpp"
#include "life/real_trains.hpp"
#include "life/street_models.hpp"
#include "life/statue_figures.hpp"

namespace {

constexpr std::string_view kGlass = "black_concrete";
constexpr std::string_view kTyre = "coal_block";
constexpr std::string_view kLamp = "sea_lantern";
constexpr std::string_view kTail = "red_concrete";
constexpr std::string_view kChrome = "light_gray_concrete";

class Shape {
public:
    explicit Shape(std::string name) { model_.name = std::move(name); }

    // From one corner to the other; z points forward, x to the left.
    Shape& box(std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1) {
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(x0), f(y0), f(z0), f(x1 - x0), f(y1 - y0), f(z1 - z0)});
        return *this;
    }
    Shape& wide(std::string_view block, double width, double y0, double y1, double z0, double z1) {
        return box(block, -width / 2, width / 2, y0, y1, z0, z1);
    }
    // A box turned about its own middle: tipped forwards, or leaning over to the left.
    Shape& tipped(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees) {
        const double half = degrees * std::numbers::pi / 360;
        const double s = std::sin(half), c = std::cos(half);
        const double cos = std::cos(2 * half), sin = std::sin(2 * half);
        // The part is turned about its corner, so start from where the corner ends up.
        const double cy = height / 2 * cos - length / 2 * sin, cz = height / 2 * sin + length / 2 * cos;
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(x - width / 2), f(y - cy), f(z - cz), f(width), f(height), f(length), f(s), 0, 0, f(c)});
        return *this;
    }
    Shape& leaning(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees) {
        const double half = degrees * std::numbers::pi / 360;
        const double s = std::sin(half), c = std::cos(half);
        const double cos = std::cos(2 * half), sin = std::sin(2 * half);
        const double cx = width / 2 * cos - height / 2 * sin, cy = width / 2 * sin + height / 2 * cos;
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(x - cx), f(y - cy), f(z - length / 2), f(width), f(height), f(length), 0, 0, f(s), f(c)});
        return *this;
    }
    // An upright plank between two places on the ground.
    Shape& plank(std::string_view block, double from_x, double from_z, double to_x, double to_z, double y0, double y1, double thickness) {
        const double dx = to_x - from_x, dz = to_z - from_z, half = std::atan2(dx, dz) / 2, length = std::hypot(dx, dz);
        const auto f = [](double v) { return static_cast<float>(v); };
        // Its corner lies half a thickness to the right of the line, seen along it.
        const double cx = from_x - dz / length * thickness / 2, cz = from_z + dx / length * thickness / 2;
        model_.parts.push_back({std::string(block), f(cx), f(y0), f(cz), f(thickness), f(y1 - y0), f(length), 0, f(std::sin(half)), 0, f(std::cos(half))});
        return *this;
    }
    // Two square bars, one turned by an eighth, look round. One bar reaches from the left wheel to the right one.
    Shape& axle(double z, double width, double diameter) {
        const double side = diameter * 0.924 * 0.84;
        tipped(kTyre, 0, diameter / 2, z, width, side, side, 0);
        return tipped(kTyre, 0, diameter / 2, z, width - 0.02, side, side, 45);
    }
    Shape& wheel(double x, double z, double width, double diameter, std::string_view tyre, std::string_view hub) {
        const double side = diameter * 0.924 * 0.84;
        tipped(tyre, x, diameter / 2, z, width, side, side, 0);
        tipped(tyre, x, diameter / 2, z, width - 0.02, side, side, 45);
        return tipped(hub, x, diameter / 2, z, width + 0.06, diameter * 0.35, diameter * 0.35, 0);
    }
    // Headlamps at the front, a red strip at the back.
    Shape& lights(double width, double y, double front, double back) {
        box(kLamp, width / 2 - 0.45, width / 2 - 0.08, y, y + 0.22, front - 0.1, front + 0.03);
        box(kLamp, -width / 2 + 0.08, -width / 2 + 0.45, y, y + 0.22, front - 0.1, front + 0.03);
        return wide(kTail, width - 0.1, y, y + 0.16, back - 0.03, back + 0.1);
    }
    // Puts the model's own place at a seat, so that a rider sits right.
    Model from(double seat_y, double seat_z) {
        for (ModelPart& part : model_.parts) {
            part.y -= static_cast<float>(seat_y);
            part.z -= static_cast<float>(seat_z);
        }
        return std::move(model_);
    }
    Model done() { return from(0, 0); }

private:
    Model model_;
};

Model saloon(std::string_view paint) {
    return Shape(std::format("saloon {}", paint))
        .wide(paint, 1.96, 0.3, 0.92, -2.1, 2.1)
        .wide(kGlass, 1.74, 0.92, 1.46, -1.35, 0.85)
        .wide(paint, 1.78, 1.46, 1.56, -1.15, 0.45)
        .wide(paint, 1.77, 0.92, 1.5, -0.42, -0.28)
        .axle(1.3, 2.0, 0.66).axle(-1.3, 2.0, 0.66)
        .lights(1.96, 0.6, 2.1, -2.1)
        .wide(kChrome, 1.5, 0.34, 0.52, 2.0, 2.12)
        .done();
}

Model hatchback(std::string_view paint) {
    return Shape(std::format("hatchback {}", paint))
        .wide(paint, 1.86, 0.3, 0.98, -1.75, 1.75)
        .wide(kGlass, 1.68, 0.98, 1.56, -1.65, 0.8)
        .wide(paint, 1.72, 1.56, 1.66, -1.7, 0.4)
        .wide(paint, 1.71, 0.98, 1.6, -1.0, -0.8)
        .axle(1.15, 1.9, 0.64).axle(-1.15, 1.9, 0.64)
        .lights(1.86, 0.66, 1.75, -1.75)
        .done();
}

Model suv(std::string_view paint) {
    return Shape(std::format("suv {}", paint))
        .wide(paint, 2.1, 0.42, 1.14, -2.25, 2.25)
        .wide(kGlass, 1.92, 1.14, 1.78, -2.1, 0.95)
        .wide(paint, 1.96, 1.78, 1.9, -2.15, 0.6)
        .wide(paint, 1.95, 1.14, 1.8, -0.55, -0.4)
        .wide("gray_concrete", 2.14, 0.4, 0.56, -2.0, 2.0)
        .axle(1.4, 2.16, 0.84).axle(-1.4, 2.16, 0.84)
        .lights(2.1, 0.82, 2.25, -2.25)
        .box("black_concrete", 0.75, 0.82, 1.9, 1.98, -1.9, 0.3).box("black_concrete", -0.82, -0.75, 1.9, 1.98, -1.9, 0.3)
        .done();
}

Model sports(std::string_view paint) {
    return Shape(std::format("sports car {}", paint))
        .wide(paint, 2.0, 0.24, 0.7, -2.1, 2.1)
        .wide(paint, 1.9, 0.7, 0.84, -2.05, -0.2)
        .tipped(kGlass, 0, 0.88, 0.55, 1.66, 0.08, 1.15, 26)
        .wide(kGlass, 1.62, 0.8, 1.16, -1.1, 0.1)
        .wide(paint, 1.64, 1.14, 1.22, -0.9, 0.1)
        .wide(paint, 1.9, 1.04, 1.1, -2.1, -1.8)
        .box("black_concrete", 0.6, 0.7, 0.84, 1.05, -2.0, -1.9).box("black_concrete", -0.7, -0.6, 0.84, 1.05, -2.0, -1.9)
        .axle(1.3, 2.04, 0.62).axle(-1.3, 2.04, 0.62)
        .lights(2.0, 0.48, 2.1, -2.1)
        .done();
}

Model taxi() {
    Model m = saloon("yellow_concrete");
    Shape extra("taxi");
    extra.wide("black_concrete", 1.98, 0.66, 0.76, -1.6, 1.6).wide("white_concrete", 0.7, 1.56, 1.74, -0.5, -0.25);
    const Model more = extra.done();
    m.name = "taxi";
    m.parts.insert(m.parts.end(), more.parts.begin(), more.parts.end());
    return m;
}

Model police() {
    Model m = saloon("white_concrete");
    Shape extra("police car");
    extra.wide("blue_concrete", 1.98, 0.56, 0.78, -1.9, 1.9)
        .box("blue_concrete", 0.08, 0.7, 1.56, 1.7, -0.5, -0.25).box("red_concrete", -0.7, -0.08, 1.56, 1.7, -0.5, -0.25);
    const Model more = extra.done();
    m.name = "police car";
    m.parts.insert(m.parts.end(), more.parts.begin(), more.parts.end());
    return m;
}

Shape van_shape(std::string name, std::string_view paint) {
    Shape s(std::move(name));
    s.wide(paint, 2.1, 0.4, 2.2, -2.6, 1.5)
        .wide(paint, 2.1, 0.4, 1.2, 1.5, 2.6)
        .wide(kGlass, 1.98, 1.2, 2.0, 1.4, 2.0)
        .wide(kGlass, 2.12, 1.3, 1.95, 0.55, 1.42)
        .tipped(kGlass, 0, 1.55, 2.08, 1.9, 0.06, 0.95, 60)
        .axle(1.75, 2.14, 0.74).axle(-1.65, 2.14, 0.74)
        .lights(2.1, 0.75, 2.6, -2.6);
    return s;
}

Model van(std::string_view paint) { return van_shape(std::format("van {}", paint), paint).done(); }

Model ambulance() {
    return van_shape("ambulance", "white_concrete")
        .wide("red_concrete", 2.13, 0.95, 1.2, -2.62, 1.4)
        .box("blue_concrete", 0.2, 0.85, 2.2, 2.38, 0.9, 1.25).box("blue_concrete", -0.85, -0.2, 2.2, 2.38, 0.9, 1.25)
        .wide("red_concrete", 2.14, 1.5, 1.66, -0.75, -0.15).wide("red_concrete", 2.15, 1.28, 1.88, -0.53, -0.37)
        .done();
}

Model pickup(std::string_view paint) {
    return Shape(std::format("pickup {}", paint))
        .wide(paint, 2.06, 0.42, 1.08, 0.1, 2.4)
        .wide(paint, 2.06, 0.42, 0.72, -2.4, 0.1)
        .box(paint, 0.93, 1.03, 0.7, 1.14, -2.4, 0.1).box(paint, -1.03, -0.93, 0.7, 1.14, -2.4, 0.1)
        .wide(paint, 1.9, 0.7, 1.14, -2.4, -2.3)
        .wide(kGlass, 1.86, 1.08, 1.7, -0.1, 1.2)
        .wide(paint, 1.9, 1.7, 1.8, -0.15, 0.95)
        .axle(1.5, 2.1, 0.84).axle(-1.5, 2.1, 0.84)
        .lights(2.06, 0.76, 2.4, -2.4)
        .box("hay_block", -0.6, 0.6, 0.72, 1.35, -1.8, -0.6)
        .done();
}

Model bus(std::string_view paint) {
    return Shape(std::format("bus {}", paint))
        .wide(paint, 2.5, 0.35, 1.35, -5, 5)
        .wide(kGlass, 2.46, 1.35, 2.35, -4.96, 5.02)
        .wide(paint, 2.5, 2.35, 2.85, -5, 5)
        .wide("white_concrete", 2.3, 2.85, 2.98, -4.2, 3.2)
        .wide(paint, 2.52, 1.3, 2.4, -3.2, -3.0).wide(paint, 2.52, 1.3, 2.4, -1.2, -1.0)
        .wide(paint, 2.52, 1.3, 2.4, 0.8, 1.0).wide(paint, 2.52, 1.3, 2.4, 2.8, 3.0)
        .box("gray_concrete", -1.27, -1.2, 0.4, 2.3, 3.2, 4.3)  // doors, on the pavement's side
        .box("gray_concrete", -1.27, -1.2, 0.4, 2.3, -0.8, 0.5)
        .wide("orange_concrete", 1.6, 2.45, 2.75, 4.9, 5.04)    // where it goes
        .axle(3.1, 2.54, 0.9).axle(-3.1, 2.54, 0.9)
        .lights(2.5, 0.65, 5, -5)
        .done();
}

Model coach(std::string_view paint) {
    return Shape(std::format("coach {}", paint))
        .wide(paint, 2.5, 0.35, 1.75, -5.5, 5.4)
        .wide(kGlass, 2.46, 1.75, 2.85, -5.4, 5.3)
        .wide(paint, 2.5, 2.85, 3.2, -5.5, 4.9)
        .tipped(kGlass, 0, 2.2, 5.32, 2.36, 0.06, 1.9, 82)
        .wide("white_concrete", 2.53, 1.1, 1.3, -5.3, 5.2)
        .wide(paint, 2.52, 1.7, 2.9, -4.7, -4.4).wide(paint, 2.52, 1.7, 2.9, -0.1, 0.1)
        .wide("gray_concrete", 1.8, 3.2, 3.36, -3.6, -1.6)
        .axle(3.5, 2.54, 0.95).axle(-3.0, 2.54, 0.95)
        .lights(2.5, 0.65, 5.4, -5.5)
        .done();
}

// Half of a tram, 11.7 long; the other half is the same the other way round, so that it can leave again as it came.
Model tram(bool leads) {
    const double front = leads ? 1 : -1;
    Shape s(leads ? "tram front" : "tram rear");
    const auto wide = [&](std::string_view block, double width, double y0, double y1, double z0, double z1) {
        s.wide(block, width, y0, y1, front > 0 ? z0 : -z1, front > 0 ? z1 : -z0);
    };
    wide("white_concrete", 2.5, 0.3, 1.25, -5.85, 5.2);
    wide(kGlass, 2.46, 1.25, 2.45, -5.8, 5.2);
    wide("white_concrete", 2.5, 2.45, 3.05, -5.85, 5.2);
    wide("lime_concrete", 2.52, 0.95, 1.2, -5.8, 5.0);
    wide("light_gray_concrete", 1.9, 3.05, 3.3, -4.5, 3.6);
    for (const double z : {-3.4, -0.4, 2.6}) {
        wide("white_concrete", 2.52, 1.2, 2.5, z - 0.12, z + 0.12);
    }
    // Doors on both sides, for platforms are left and right.
    for (const double z : {-4.8, -1.9, 3.9}) {
        wide("gray_concrete", 2.54, 0.35, 2.4, z - 0.65, z + 0.65);
    }
    wide("white_concrete", 2.3, 0.3, 1.2, 5.2, 5.75);
    wide(kGlass, 2.26, 1.2, 2.5, 5.2, 5.6);
    wide("white_concrete", 2.3, 2.5, 2.95, 5.2, 5.5);
    wide("orange_concrete", 1.5, 2.55, 2.85, 5.45, 5.54);  // number and destination
    for (const double x : {-0.85, 0.85}) {
        // It drives either way, so both ends have both kinds of lamp.
        s.box(kLamp, x - 0.15, x + 0.15, 0.7, 0.9, front > 0 ? 5.7 : -5.8, front > 0 ? 5.8 : -5.7);
        s.box(kTail, x * 0.6 - 0.1, x * 0.6 + 0.1, 0.72, 0.88, front > 0 ? 5.7 : -5.8, front > 0 ? 5.8 : -5.7);
    }
    wide("black_wool", 2.1, 0.5, 2.9, -6.1, -5.85);  // the bellows
    wide("gray_concrete", 2.1, 0.08, 0.3, 1.2, 4.2);
    wide("gray_concrete", 2.1, 0.08, 0.3, -4.6, -1.8);
    if (!leads) {
        s.tipped("gray_concrete", 0, 3.75, 0.4, 0.1, 0.08, 1.7, 30).tipped("gray_concrete", 0, 4.45, 0.5, 0.1, 0.08, 1.5, -30);
        s.wide("gray_concrete", 1.5, 4.8, 4.88, -0.3, 0.0);  // to the wire
    }
    return s.done();
}

Model old_tram() {
    return Shape("old tram")
        .wide("red_terracotta", 2.5, 0.4, 1.4, -6.4, 6.4)
        .wide("yellow_terracotta", 2.52, 1.3, 1.5, -6.3, 6.3)
        .wide(kGlass, 2.4, 1.5, 2.35, -6.3, 6.3)
        .wide("red_terracotta", 2.5, 1.4, 2.4, -6.4, -6.2).wide("red_terracotta", 2.5, 1.4, 2.4, -4.2, -4.0)
        .wide("red_terracotta", 2.5, 1.4, 2.4, -2.1, -1.5).wide("red_terracotta", 2.5, 1.4, 2.4, 1.5, 2.1)
        .wide("red_terracotta", 2.5, 1.4, 2.4, 4.0, 4.2).wide("red_terracotta", 2.5, 1.4, 2.4, 6.2, 6.4)
        .wide("yellow_terracotta", 2.5, 2.35, 2.7, -6.4, 6.4)
        .wide("light_gray_concrete", 2.1, 2.7, 3.0, -6.2, 6.2)
        .wide("gray_concrete", 2.1, 0.1, 0.4, -4.4, -1.6).wide("gray_concrete", 2.1, 0.1, 0.4, 1.6, 4.4)
        .wide("oak_planks", 2.54, 0.35, 0.45, -1.4, 1.4)
        .tipped("gray_concrete", 0, 3.8, -2, 0.1, 0.1, 4.2, 25)
        .lights(1.6, 0.8, 6.4, -6.4)
        .done();
}

Model fire_engine() {
    return Shape("fire engine")
        .wide("red_concrete", 2.5, 0.5, 2.6, 1.9, 4)
        .wide("red_concrete", 2.5, 0.5, 2.3, -4, 1.7)
        .wide(kGlass, 2.54, 1.5, 2.25, 2.3, 3.7)
        .wide(kGlass, 2.3, 1.45, 2.3, 3.9, 4.04)
        .wide("white_concrete", 2.53, 0.95, 1.15, -3.95, 3.95)
        .wide(kChrome, 2.54, 1.3, 2.1, -2.6, -0.2)
        .box("blue_concrete", 0.3, 1.1, 2.6, 2.82, 2.9, 3.3).box("blue_concrete", -1.1, -0.3, 2.6, 2.82, 2.9, 3.3)
        .box("iron_block", 0.42, 0.54, 2.5, 2.64, -4.2, 1.8).box("iron_block", -0.54, -0.42, 2.5, 2.64, -4.2, 1.8)
        .wide("iron_block", 1.0, 2.52, 2.6, -3.6, -3.5).wide("iron_block", 1.0, 2.52, 2.6, -2.2, -2.1)
        .wide("iron_block", 1.0, 2.52, 2.6, -0.8, -0.7).wide("iron_block", 1.0, 2.52, 2.6, 0.6, 0.7)
        .axle(2.4, 2.54, 0.95).axle(-2.4, 2.54, 0.95)
        .lights(2.5, 0.7, 4, -4)
        .done();
}

Model tractor_unit(std::string_view paint) {
    return Shape(std::format("lorry {}", paint))
        .wide(paint, 2.4, 0.6, 1.6, 0.3, 2.3)
        .wide(kGlass, 2.36, 1.6, 2.35, 0.4, 2.26)
        .wide(paint, 2.4, 2.35, 2.95, 0.3, 2.1)
        .wide(paint, 2.42, 1.55, 2.4, 0.3, 0.8)
        .wide("gray_concrete", 1.6, 0.55, 0.85, -2.3, 0.4)
        .wide(kChrome, 1.6, 0.75, 1.4, 2.25, 2.36)
        .box(kChrome, 0.95, 1.1, 0.9, 3.2, 0.1, 0.25).box(kChrome, -1.1, -0.95, 0.9, 3.2, 0.1, 0.25)
        .axle(1.5, 2.44, 0.95).axle(-1.4, 2.44, 0.95)
        .lights(2.4, 0.75, 2.3, -2.3)
        .done();
}

Model box_trailer(std::string_view cover, std::string_view stripe) {
    return Shape(std::format("trailer {}", cover))
        .wide(cover, 2.5, 0.95, 3.5, -4.25, 4.25)
        .wide("gray_concrete", 1.8, 0.7, 0.95, -4.2, 4.0)
        .wide(stripe, 2.53, 1.9, 2.4, -4.0, 4.0)
        .wide(kChrome, 2.3, 1.05, 3.4, -4.29, -4.2)
        .axle(-3.1, 2.5, 0.95).axle(-2.0, 2.5, 0.95)
        .wide(kTail, 2.4, 0.72, 0.88, -4.3, -4.2)
        .done();
}

Model tank_trailer() {
    return Shape("tank trailer")
        .leaning("iron_block", 0, 2.05, 0, 1.76, 1.76, 8.4, 0)
        .leaning("iron_block", 0, 2.05, 0, 1.76, 1.76, 8.3, 45)
        .leaning("orange_concrete", 0, 2.05, -1.8, 1.8, 1.8, 0.4, 0).leaning("orange_concrete", 0, 2.05, -1.8, 1.8, 1.8, 0.38, 45)
        .leaning("orange_concrete", 0, 2.05, 1.8, 1.8, 1.8, 0.4, 0).leaning("orange_concrete", 0, 2.05, 1.8, 1.8, 1.8, 0.38, 45)
        .wide("gray_concrete", 1.8, 0.7, 0.95, -4.2, 4.0)
        .wide(kChrome, 0.6, 3.2, 3.4, -3.2, 3.2)
        .axle(-3.1, 2.4, 0.95).axle(-2.0, 2.4, 0.95)
        .wide(kTail, 2.2, 0.72, 0.88, -4.25, -4.15)
        .done();
}

constexpr double kMotorcycleSeat = 0.85, kBicycleSeat = 0.95, kTractorSeat = 1.35, kCartSeat = 1.3, kWagonSeat = 1.45;
constexpr double kMotorcycleSeatZ = -0.25, kBicycleSeatZ = -0.25, kTractorSeatZ = -0.6, kCartSeatZ = 0.75, kWagonSeatZ = 1.7;

Model motorcycle(std::string_view paint) {
    return Shape(std::format("motorcycle {}", paint))
        .wide(paint, 0.34, 0.6, 0.98, -0.05, 0.6)
        .wide("black_concrete", 0.36, 0.72, 0.84, -0.85, 0)
        .wide("gray_concrete", 0.4, 0.28, 0.62, -0.35, 0.4)
        .tipped(kChrome, 0, 0.72, 0.8, 0.2, 0.95, 0.08, 25 - 50)
        .wide("black_concrete", 0.85, 1.06, 1.13, 0.52, 0.6)
        .wide(kLamp, 0.24, 0.84, 1.04, 0.66, 0.8)
        .wide(kTail, 0.2, 0.74, 0.84, -0.92, -0.84)
        .wheel(0, 0.85, 0.16, 0.68, kTyre, kChrome).wheel(0, -0.7, 0.2, 0.68, kTyre, kChrome)
        .from(kMotorcycleSeat, kMotorcycleSeatZ);
}

Model bicycle(std::string_view paint) {
    return Shape(std::format("bicycle {}", paint))
        .tipped(paint, 0, 0.62, 0.12, 0.06, 0.06, 0.85, -30)
        .tipped(paint, 0, 0.84, 0.1, 0.05, 0.05, 0.75, -3)
        .tipped(paint, 0, 0.62, -0.22, 0.06, 0.62, 0.06, -12)
        .tipped(paint, 0, 0.66, 0.6, 0.06, 0.75, 0.06, -18)
        .wide("black_concrete", 0.22, 0.88, 0.94, -0.45, -0.15)
        .wide("black_concrete", 0.6, 1.02, 1.08, 0.44, 0.5)
        .tipped(paint, 0, 0.36, -0.36, 0.05, 0.05, 0.55, 5)
        .wheel(0, 0.68, 0.07, 0.7, kTyre, kChrome).wheel(0, -0.62, 0.07, 0.7, kTyre, kChrome)
        .from(kBicycleSeat, kBicycleSeatZ);
}

Model farm_tractor(std::string_view paint) {
    return Shape(std::format("tractor {}", paint))
        .wide(paint, 0.9, 0.7, 1.5, 0.1, 1.75)
        .wide("black_concrete", 0.8, 0.72, 1.35, 1.7, 1.8)
        .wide(paint, 1.0, 0.7, 1.1, -1.3, 0.2)
        .box("black_concrete", 0.2, 0.32, 1.5, 2.3, 1.0, 1.12)
        .box("black_concrete", 0.62, 0.7, 1.1, 2.75, -1.3, -1.2).box("black_concrete", -0.7, -0.62, 1.1, 2.75, -1.3, -1.2)
        .box("black_concrete", 0.62, 0.7, 1.1, 2.75, 0.1, 0.2).box("black_concrete", -0.7, -0.62, 1.1, 2.75, 0.1, 0.2)
        .wide(paint, 1.6, 2.75, 2.87, -1.4, 0.3)
        .wide("black_concrete", 0.6, 1.1, 1.35, -0.85, -0.35)
        .box(paint, 0.62, 1.1, 1.52, 1.62, -1.5, -0.1).box(paint, -1.1, -0.62, 1.52, 1.62, -1.5, -0.1)
        .wheel(0.86, -0.8, 0.45, 1.55, kTyre, "yellow_concrete").wheel(-0.86, -0.8, 0.45, 1.55, kTyre, "yellow_concrete")
        .wheel(0.62, 1.2, 0.3, 0.9, kTyre, "yellow_concrete").wheel(-0.62, 1.2, 0.3, 0.9, kTyre, "yellow_concrete")
        .from(kTractorSeat, kTractorSeatZ);
}

Model cart(std::string_view load) {
    return Shape(std::format("cart {}", load))
        .wide("spruce_planks", 1.4, 0.7, 0.84, -1.2, 1.0)
        .box("oak_planks", 0.62, 0.72, 0.84, 1.3, -1.2, 0.5).box("oak_planks", -0.72, -0.62, 0.84, 1.3, -1.2, 0.5)
        .wide("oak_planks", 1.3, 0.84, 1.3, -1.25, -1.15)
        .wide("spruce_planks", 1.3, 1.18, 1.3, 0.6, 0.95)
        .box("stripped_oak_wood", 0.42, 0.5, 0.78, 0.88, 0.9, 3.2).box("stripped_oak_wood", -0.5, -0.42, 0.78, 0.88, 0.9, 3.2)
        .wide(load, 1.2, 0.84, 1.5, -1.1, 0.3)
        .wheel(0.8, -0.2, 0.12, 1.25, "stripped_spruce_wood", "iron_block").wheel(-0.8, -0.2, 0.12, 1.25, "stripped_spruce_wood", "iron_block")
        .from(kCartSeat, kCartSeatZ);
}

Model wagon(std::string_view cloth) {
    return Shape(std::format("wagon {}", cloth))
        .wide("dark_oak_planks", 1.6, 0.75, 1.35, -2.0, 1.2)
        .wide("spruce_planks", 1.4, 1.3, 1.45, 1.4, 1.95)
        .wide("dark_oak_planks", 1.5, 0.75, 0.9, 1.1, 2.1)
        .leaning(cloth, 0, 1.75, -0.45, 1.2, 1.2, 3.0, 45)
        .wide(cloth, 1.64, 1.35, 2.2, -1.9, 1.0)
        .wide("stripped_oak_wood", 0.1, 0.8, 0.92, 2.0, 4.4)
        .wheel(0.9, 1.0, 0.12, 0.95, "stripped_spruce_wood", "iron_block").wheel(-0.9, 1.0, 0.12, 0.95, "stripped_spruce_wood", "iron_block")
        .wheel(0.9, -1.3, 0.12, 1.2, "stripped_spruce_wood", "iron_block").wheel(-0.9, -1.3, 0.12, 1.2, "stripped_spruce_wood", "iron_block")
        .from(kWagonSeat, kWagonSeatZ);
}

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
    return hull(std::format("sailing boat {}", sail), "white_concrete", 8, 2.6, 0.7)
        .wide("oak_planks", 2.2, 0.7, 0.78, -3.8, 1.4)
        .wide("stripped_spruce_wood", 1.5, 0.78, 1.2, -1.0, 1.2)
        .box("stripped_spruce_wood", -0.09, 0.09, 0.7, 10.2, 0.6, 0.78)
        .box("stripped_spruce_wood", -0.07, 0.07, 1.75, 1.89, -3.4, 0.6)
        .box(sail, -0.03, 0.03, 1.9, 4.6, -3.2, 0.6).box(sail, -0.03, 0.03, 4.6, 7.2, -2.2, 0.6).box(sail, -0.03, 0.03, 7.2, 9.6, -1.1, 0.6)
        .box("white_wool", -0.02, 0.02, 1.6, 4.0, 0.8, 3.2).box("white_wool", -0.02, 0.02, 4.0, 6.4, 0.8, 2.1)
        .done();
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

// Slightly larger lamps, laid over those that the metro built; see street_furniture() there.
Model signal(bool boulevard_ns, bool boulevard_ew, int phase) {
    Shape s(std::format("signals {}{}{}", boulevard_ns ? 1 : 0, boulevard_ew ? 1 : 0, phase));
    const double a = streets::half_road(boulevard_ns) + 1, b = streets::half_road(boulevard_ew) + 1;
    for (const int sx : {-1, 1}) {
        for (const int sz : {-1, 1}) {
            const bool north_south = (sx == sz) != kDriveOnLeft;  // before the crossing, on the driver's kerb
            const Lamp shown = lamp_for(phase, north_south);
            const Lamp built = north_south ? Lamp::green : Lamp::red;
            if (shown == built) {
                continue;
            }
            // From the model's place in the crossing's middle to the post's lowest corner.
            const double x = sx * a - 0.5, z = sz * b - 0.5;
            const auto lamp = [&](std::string_view block, int height) { s.box(block, x - 0.02, x + 1.02, height - 1.02, height + 0.02, z - 0.02, z + 1.02); };
            lamp("black_concrete", built == Lamp::green ? 4 : 6);
            shown == Lamp::green ? lamp("lime_concrete", 4) : shown == Lamp::amber ? lamp("orange_concrete", 5) : lamp("red_concrete", 6);
        }
    }
    return s.done();
}

const std::vector<std::string> kRiders{"mannequin|variant=wide/kai", "mannequin|variant=slim/zuri", "mannequin|variant=wide/steve", "mannequin|variant=slim/makena",
                                       "mannequin|variant=wide/efe", "mannequin|variant=slim/noor", "mannequin|variant=wide/ari"};

std::vector<std::string> dressed(std::string_view with) {
    std::vector<std::string> out;
    for (const std::string& rider : kRiders) {
        out.push_back(rider + ";" + std::string(with));
    }
    return out;
}

}  // namespace

Fleet make_fleet() {
    Fleet fleet;
    const auto add = [&](Model model) {
        fleet.models.push_back(std::move(model));
        return static_cast<std::uint16_t>(fleet.models.size() - 1);
    };
    const auto painted = [&](auto make, std::initializer_list<std::string_view> paints) {
        std::vector<std::uint16_t> looks;
        for (const std::string_view paint : paints) {
            looks.push_back(add(make(paint)));
        }
        return looks;
    };
    constexpr std::uint16_t anywhere = only(Way::freeway) | only(Way::paved) | only(Way::street) | only(Way::boulevard);
    constexpr std::uint16_t in_town = only(Way::street) | only(Way::boulevard);
    constexpr std::uint16_t main_roads = only(Way::freeway) | only(Way::paved) | only(Way::boulevard);
    auto& k = fleet.kinds;
    k.push_back({"saloon", 4.2, 2.0, 1.56, 2.6, 17, 24, anywhere, painted(saloon, {"white_concrete", "light_gray_concrete", "gray_concrete", "blue_concrete", "red_terracotta", "cyan_terracotta"})});
    k.push_back({"hatchback", 3.5, 1.9, 1.66, 2.3, 16, 18, anywhere, painted(hatchback, {"red_concrete", "light_blue_concrete", "lime_terracotta", "white_concrete", "orange_concrete"})});
    k.push_back({"suv", 4.5, 2.16, 1.98, 2.8, 16, 14, static_cast<std::uint16_t>(anywhere | only(Way::dirt)), painted(suv, {"green_terracotta", "brown_terracotta", "light_gray_concrete", "blue_terracotta"})});
    k.push_back({"sports car", 4.2, 2.04, 1.22, 2.6, 20, 4, anywhere, painted(sports, {"red_concrete", "yellow_concrete", "purple_concrete"})});
    k.push_back({"taxi", 4.2, 2.0, 1.74, 2.6, 15, 10, in_town, {add(taxi())}});
    k.push_back({"police car", 4.2, 2.0, 1.7, 2.6, 18, 3, anywhere, {add(police())}});
    k.push_back({"ambulance", 5.2, 2.15, 2.38, 3.4, 16, 2, anywhere, {add(ambulance())}});
    k.push_back({"fire engine", 8, 2.54, 2.82, 4.8, 14, 1.5, main_roads, {add(fire_engine())}});
    k.push_back({"bus", 10, 2.54, 2.98, 6.2, 11, 5, main_roads, painted(bus, {"red_concrete", "green_concrete", "blue_concrete"})});
    k.push_back({"coach", 10.9, 2.54, 3.36, 6.5, 15, 3, only(Way::freeway) | only(Way::boulevard), painted(coach, {"purple_terracotta", "light_blue_concrete"})});
    k.push_back({"van", 5.2, 2.14, 2.2, 3.4, 15, 9, anywhere, painted(van, {"white_concrete", "yellow_terracotta", "light_blue_terracotta"})});
    k.push_back({"pickup", 4.8, 2.1, 1.8, 3, 15, 9, static_cast<std::uint16_t>(anywhere | only(Way::dirt)), painted(pickup, {"red_terracotta", "white_concrete", "green_concrete"})});
    VehicleKind lorry{"lorry", 4.7, 2.44, 3.2, 2.9, 14, 7, only(Way::freeway), painted(tractor_unit, {"blue_concrete", "white_concrete", "red_concrete"})};
    lorry.trailer_looks = {add(box_trailer("white_concrete", "blue_concrete")), add(box_trailer("light_gray_concrete", "orange_concrete")), add(box_trailer("green_terracotta", "white_concrete"))};
    lorry.trailer_length = 8.6;
    k.push_back(lorry);
    VehicleKind tanker = lorry;
    tanker.name = "tanker";
    tanker.weight = 3;
    tanker.trailer_looks = {add(tank_trailer())};
    k.push_back(tanker);
    k.push_back({"motorcycle", 2.3, 0.85, 1.7, 1.5, 19, 7, anywhere, painted(motorcycle, {"red_concrete", "black_concrete", "blue_concrete"}), kMotorcycleSeat, kMotorcycleSeatZ, {{Crew::Role::rider, dressed("head=netherite_helmet")}}});
    k.push_back({"bicycle", 2.1, 0.6, 1.7, 1.3, 5, 5, only(Way::street) | only(Way::paved) | only(Way::dirt), painted(bicycle, {"cyan_concrete", "red_concrete", "yellow_concrete"}), kBicycleSeat, kBicycleSeatZ, {{Crew::Role::rider, kRiders}}});
    k.push_back({"tractor", 3.6, 2.2, 2.87, 2, 5, 3, only(Way::paved) | only(Way::dirt), painted(farm_tractor, {"green_concrete", "red_concrete"}), kTractorSeat, kTractorSeatZ, {{Crew::Role::rider, {"villager|profession=farmer", "villager|profession=shepherd"}}}});
    const std::vector<std::string> drivers{"villager|profession=farmer", "villager|profession=leatherworker", "villager|profession=fletcher", "villager|profession=mason"};
    k.push_back({"donkey cart", 5.2, 1.7, 1.9, 2.4, 1.7, 5, only(Way::old_town) | only(Way::dirt), {add(cart("hay_block")), add(cart("melon")), add(cart("oak_log")), add(cart("barrel"))}, kCartSeat, kCartSeatZ,
                 {{Crew::Role::rider, drivers}, {Crew::Role::walks_ahead, {"donkey|", "mule|"}, 2.35, 0}}, {}, 0, 1.3});
    // The horse belongs to its length: with the points that follow the lane far apart, it keeps to the road in a sharp bend.
    k.push_back({"wagon", 6.7, 1.9, 2.6, 4.2, 1.6, 2, only(Way::old_town), {add(wagon("white_wool")), add(wagon("light_gray_wool"))}, kWagonSeat, kWagonSeatZ,
                 {{Crew::Role::rider, drivers}, {Crew::Role::walks_ahead, {"horse|variant=brown", "horse|variant=chestnut"}, 3.3, 0}}, {}, 0, 1.25});
    k.push_back({"rider", 2.6, 1.4, 2.4, 1.3, 2.6, 5, only(Way::old_town) | only(Way::dirt), {}, 0, 0,
                 {{Crew::Role::walks_ahead, {"horse|variant=brown", "horse|variant=white", "horse|variant=dark_brown", "horse|variant=gray", "horse|variant=chestnut"}, 0, 0},
                  {Crew::Role::rider, dressed("chest=leather_chestplate")}}});
    k.push_back({"sailing boat", 8, 2.6, 10.2, 4, 3, 6, only(Way::sea), painted(sailing_boat, {"white_wool", "red_wool", "light_blue_wool"})});
    k.push_back({"fishing boat", 10, 3.2, 5.6, 5, 3, 5, only(Way::sea), painted(fishing_boat, {"blue_concrete", "green_concrete", "red_concrete"})});
    k.push_back({"freighter", 30, 7.2, 10, 15, 3.5, 1, only(Way::sea), {add(freighter())}});
    VehicleKind city_tram{"tram", 11.7, 2.54, 3.3, 7, 11, 8, only(Way::tram), {add(tram(true))}};
    city_tram.trailer_looks = {add(tram(false))};
    city_tram.trailer_length = 11.7;
    k.push_back(city_tram);
    k.push_back({"old tram", 12.8, 2.54, 3, 6.5, 9, 1, only(Way::tram), {add(old_tram())}});
    k.push_back({"rubbish truck", 7, 2.5, 3.1, 4.2, 10, 2, in_town, {add(rubbish_truck())}});
    k.push_back({"parcel van", 5.2, 2.14, 2.3, 3.4, 14, 3, in_town, {add(parcel_van())}});
    k.push_back({"street sweeper", 4.6, 2.1, 2.5, 2.6, 5, 1, in_town, {add(street_sweeper())}});
    for (const bool ns : {false, true}) {
        for (const bool ew : {false, true}) {
            for (int phase = 0; phase < kSignalPhases; ++phase) {
                if (phase == 0) {
                    fleet.signals.models[ns][ew][phase] = 0xffff;  // what the metro built
                } else {
                    fleet.signals.models[ns][ew][phase] = add(signal(ns, ew, phase));
                }
            }
        }
    }
    for (Model& model : train_models()) { fleet.models.push_back(std::move(model)); }
    for (Model& model : gate_models()) { fleet.models.push_back(std::move(model)); }
    for (Model& model : street_models()) {
        add(std::move(model));
    }
    for (Model& m : statue_models()) {
        add(std::move(m));
    }
    return fleet;
}
