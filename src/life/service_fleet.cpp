#include "life/service_fleet.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <string>
#include <utility>

#include "life/places.hpp"

namespace services {

namespace {

constexpr std::string_view kGlass = "black_concrete", kTyre = "coal_block", kLamp = "sea_lantern", kTail = "red_concrete", kSteel = "light_gray_concrete";

class Build {
public:
    explicit Build(std::string name) { model_.name = std::move(name); }

    // From one corner to the other; z points forward, x to the left.
    Build& box(std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1) {
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(x0), f(y0), f(z0), f(x1 - x0), f(y1 - y0), f(z1 - z0)});
        return *this;
    }
    Build& wide(std::string_view block, double width, double y0, double y1, double z0, double z1) { return box(block, -width / 2, width / 2, y0, y1, z0, z1); }
    // About its own middle, tipped forwards by so many degrees.
    Build& tipped(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees) {
        const double a = degrees * std::numbers::pi / 180, s = std::sin(a / 2), c = std::cos(a / 2);
        const double cy = height / 2 * std::cos(a) - length / 2 * std::sin(a), cz = height / 2 * std::sin(a) + length / 2 * std::cos(a);
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(x - width / 2), f(y - cy), f(z - cz), f(width), f(height), f(length), f(s), 0, 0, f(c)});
        return *this;
    }
    // The same, turned about the upright axis: a cube seen from all sides.
    Build& turned(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees) {
        const double a = degrees * std::numbers::pi / 180, s = std::sin(a / 2), c = std::cos(a / 2);
        const double cx = width / 2 * std::cos(a) + length / 2 * std::sin(a), cz = -width / 2 * std::sin(a) + length / 2 * std::cos(a);
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(x - cx), f(y - height / 2), f(z - cz), f(width), f(height), f(length), 0, f(s), 0, f(c)});
        return *this;
    }
    Build& axle(double z, double width, double diameter) {
        const double side = diameter * 0.924 * 0.84;
        tipped(kTyre, 0, diameter / 2, z, width, side, side, 0);
        return tipped(kTyre, 0, diameter / 2, z, width - 0.02, side, side, 45);
    }
    Build& wheel(double x, double z, double width, double diameter) {
        const double side = diameter * 0.924 * 0.84;
        tipped(kTyre, x, diameter / 2, z, width, side, side, 0);
        return tipped(kTyre, x, diameter / 2, z, width - 0.02, side, side, 45);
    }
    Build& lights(double width, double y, double front, double back) {
        box(kLamp, width / 2 - 0.45, width / 2 - 0.08, y, y + 0.22, front - 0.1, front + 0.03);
        box(kLamp, -width / 2 + 0.08, -width / 2 + 0.45, y, y + 0.22, front - 0.1, front + 0.03);
        return wide(kTail, width - 0.1, y, y + 0.16, back - 0.03, back + 0.1);
    }
    // A driver's cab over the front axle.
    Build& cab(std::string_view paint, double width, double top, double back, double front) {
        return wide(paint, width, 0.5, 1.35, back, front)
            .wide(kGlass, width - 0.06, 1.35, top - 0.3, back + 0.1, front - 0.04)
            .wide(paint, width, top - 0.3, top, back, front - 0.1)
            .wide(paint, width + 0.01, 1.3, top - 0.25, back, back + 0.35)
            .wide(kSteel, width - 0.5, 0.55, 0.85, front, front + 0.06);
    }
    Model done() { return std::move(model_); }

private:
    Model model_;
};

// All of them turn in an ordinary street, so none is longer than seven blocks.
Model fire_appliance() {
    return Build("fire appliance")
        .cab("red_concrete", 2.4, 2.65, 1.1, 3.4)
        .wide("red_concrete", 2.4, 0.5, 2.5, -3.4, 1.0)
        .wide("white_concrete", 2.43, 1.0, 1.2, -3.36, 3.3)
        .wide("yellow_concrete", 2.42, 0.78, 0.88, -3.36, 3.3)
        .wide(kSteel, 2.44, 1.35, 2.2, -2.9, -0.2)
        .wide("gray_concrete", 2.45, 1.35, 2.2, -1.65, -1.55)
        .wide("gray_concrete", 2.42, 1.5, 2.1, 0.0, 0.7)
        .wide("blue_concrete", 1.9, 2.65, 2.8, 2.3, 2.7)
        .box("iron_block", 0.35, 0.45, 2.55, 2.68, -3.5, 1.2).box("iron_block", -0.45, -0.35, 2.55, 2.68, -3.5, 1.2)
        .wide("iron_block", 0.8, 2.57, 2.64, -3.1, -3.0).wide("iron_block", 0.8, 2.57, 2.64, -2.1, -2.0).wide("iron_block", 0.8, 2.57, 2.64, -1.1, -1.0).wide("iron_block", 0.8, 2.57, 2.64, -0.1, 0.0)
        .axle(2.0, 2.44, 0.92).axle(-1.7, 2.44, 0.92)
        .lights(2.4, 0.62, 3.4, -3.4)
        .done();
}

Model rubbish_truck() {
    return Build("rubbish truck")
        .cab("white_concrete", 2.4, 2.6, 1.7, 3.4)
        .wide("green_concrete", 2.4, 0.75, 2.95, -2.3, 1.5)
        .wide("lime_concrete", 2.43, 1.5, 1.8, -2.2, 1.4)
        .tipped("green_terracotta", 0, 2.1, -2.55, 2.36, 1.9, 1.2, -18)
        .wide("black_concrete", 2.0, 0.95, 1.7, -3.25, -2.6)
        .box("yellow_concrete", 1.05, 1.2, 0.8, 1.9, -3.4, -3.25).box("yellow_concrete", -1.2, -1.05, 0.8, 1.9, -3.4, -3.25)
        .wide("gray_concrete", 2.2, 0.42, 0.55, -3.45, -2.7)  // where the crew stand
        .wide("gray_concrete", 1.7, 0.5, 0.78, -2.7, 1.7)
        .wide("orange_concrete", 1.0, 2.6, 2.72, 2.4, 2.7)
        .axle(2.3, 2.44, 0.92).axle(-1.5, 2.44, 0.92)
        .lights(2.4, 0.6, 3.4, -3.4)
        .done();
}

Model sweeper() {
    return Build("street sweeper")
        .wide("orange_concrete", 1.8, 0.45, 1.1, 0.4, 2.0).wide(kGlass, 1.74, 1.1, 1.95, 0.5, 1.94).wide("white_concrete", 1.8, 1.95, 2.1, 0.3, 1.8)
        .wide("white_concrete", 1.8, 0.6, 1.95, -2.0, 0.3).wide("orange_concrete", 1.83, 1.2, 1.45, -1.95, 0.25)
        .wide("orange_concrete", 0.5, 2.1, 2.22, 0.8, 1.1)
        .turned("brown_wool", -0.75, 0.14, 1.75, 0.75, 0.2, 0.75, 0).turned("brown_wool", -0.75, 0.14, 1.75, 0.75, 0.18, 0.75, 45)
        .turned("brown_wool", 0.75, 0.14, 1.75, 0.75, 0.2, 0.75, 0).turned("brown_wool", 0.75, 0.14, 1.75, 0.75, 0.18, 0.75, 45)
        .tipped("brown_wool", 0, 0.25, -0.2, 1.7, 0.4, 0.4, 45)
        .axle(1.1, 1.84, 0.62).axle(-1.3, 1.84, 0.62)
        .lights(1.8, 0.7, 2.0, -2.0)
        .done();
}

Model post_van() {
    return Build("post van")
        .wide("yellow_concrete", 2.0, 0.4, 2.15, -2.4, 1.0).wide("yellow_concrete", 2.0, 0.4, 1.15, 1.0, 2.4)
        .tipped(kGlass, 0, 1.55, 1.55, 1.8, 0.08, 1.15, 50).wide(kGlass, 2.02, 1.25, 1.9, 0.2, 1.0).wide(kGlass, 1.9, 1.15, 1.6, 0.9, 1.6)
        .wide("blue_concrete", 2.02, 0.85, 1.05, -2.38, 2.3)
        .wide("white_concrete", 2.03, 1.3, 1.85, -1.7, -0.7).wide("yellow_concrete", 2.04, 1.38, 1.44, -1.6, -0.8)  // a letter on its side
        .axle(1.6, 2.04, 0.7).axle(-1.5, 2.04, 0.7)
        .lights(2.0, 0.62, 2.4, -2.4)
        .done();
}

Model works_truck() {
    Build b("works truck");
    b.cab("orange_concrete", 2.3, 2.4, 1.3, 3.0)
        .wide("gray_concrete", 2.3, 0.75, 0.95, -3.0, 1.2)
        .box("orange_concrete", 1.06, 1.15, 0.95, 1.35, -3.0, 1.2).box("orange_concrete", -1.15, -1.06, 0.95, 1.35, -3.0, 1.2)
        .wide("white_concrete", 2.32, 0.8, 0.9, -2.9, 1.1)
        .wide("orange_concrete", 1.0, 2.4, 2.52, 1.8, 2.1)
        .box("yellow_concrete", -0.9, 0.9, 1.3, 2.3, -3.0, -2.9).box("black_concrete", -0.5, 0.5, 1.7, 1.9, -3.05, -2.95);  // an arrow board
    for (int i = 0; i < 4; ++i) {
        const double x = i % 2 == 0 ? -0.5 : 0.5, z = -1.9 + i / 2 * 0.9;
        b.box("orange_concrete", x - 0.18, x + 0.18, 0.95, 1.6, z - 0.18, z + 0.18).box("white_concrete", x - 0.19, x + 0.19, 1.2, 1.35, z - 0.19, z + 0.19);
    }
    return b.box("smooth_stone", -0.8, 0.8, 0.95, 1.3, 0.1, 1.0).axle(2.0, 2.34, 0.85).axle(-1.6, 2.34, 0.85).lights(2.3, 0.6, 3.0, -3.0).done();
}

constexpr double kTowBed = 1.0;

Model tow_truck() {
    return Build("tow truck")
        .cab("blue_concrete", 2.3, 2.4, 1.8, 3.4)
        .wide("gray_concrete", 2.2, 0.75, kTowBed - 0.02, -3.4, 1.6)
        .box("yellow_concrete", 1.05, 1.14, 0.8, 1.1, -3.4, 1.6).box("yellow_concrete", -1.14, -1.05, 0.8, 1.1, -3.4, 1.6)
        .wide("yellow_concrete", 2.1, 1.0, 2.2, 1.55, 1.68).wide("gray_concrete", 0.6, 1.0, 1.5, 1.2, 1.5)
        .wide("orange_concrete", 1.2, 2.4, 2.52, 2.3, 2.6)
        .axle(2.4, 2.34, 0.85).axle(-1.7, 2.34, 0.85)
        .lights(2.3, 0.55, 3.4, -3.4)
        .done();
}

Model plough() {
    return Build("snow plough")
        .cab("orange_concrete", 2.3, 2.6, 0.9, 2.5)
        .wide("orange_concrete", 2.2, 0.8, 1.9, -3.0, 0.7).wide("white_concrete", 2.0, 1.9, 2.1, -2.9, 0.6)  // full of grit
        .tipped("yellow_concrete", 0, 0.65, 3.05, 2.6, 1.1, 0.14, -22).tipped("black_concrete", 0, 0.18, 2.95, 2.6, 0.2, 0.18, -22)
        .wide("gray_concrete", 1.0, 0.5, 0.75, 2.4, 3.0).wide("orange_concrete", 1.2, 2.6, 2.74, 1.5, 1.9)
        .wide("gray_concrete", 0.8, 0.35, 0.75, -3.35, -3.0)
        .axle(1.7, 2.34, 0.95).axle(-1.8, 2.34, 0.95)
        .lights(2.3, 1.05, 2.52, -3.0)
        .done();
}

Model roof_lamp(std::string name, std::string_view colour) {
    return Build(std::move(name)).box(colour, -0.27, 0.27, -0.03, 0.2, -0.18, 0.18).box(kLamp, -0.2, 0.2, 0.02, 0.23, -0.2, 0.2).done();
}

Model cone() {
    return Build("cone").wide("black_concrete", 0.42, 0, 0.05, -0.21, 0.21).wide("orange_concrete", 0.26, 0.05, 0.3, -0.13, 0.13)
        .wide("white_concrete", 0.21, 0.3, 0.46, -0.105, 0.105).wide("orange_concrete", 0.14, 0.46, 0.68, -0.07, 0.07).done();
}

Model barrier() {
    Build b("barrier");
    for (int i = 0; i < 6; ++i) {
        b.box(i % 2 == 0 ? "red_concrete" : "white_concrete", -1.2 + i * 0.4, -0.8 + i * 0.4, 0.75, 1.0, -0.04, 0.04);
    }
    return b.box("gray_concrete", -1.0, -0.9, 0, 0.75, -0.25, 0.25).box("gray_concrete", 0.9, 1.0, 0, 0.75, -0.25, 0.25)
        .box("ochre_froglight", -1.1, -0.95, 1.0, 1.18, -0.08, 0.08).box("ochre_froglight", 0.95, 1.1, 1.0, 1.18, -0.08, 0.08).done();
}

// A red-edged triangle on a stand, made of steps.
Model triangle(std::string name, double size, bool man) {
    Build b(std::move(name));
    constexpr int kSteps = 6;
    for (int i = 0; i < kSteps; ++i) {
        const double half = size / 2 * (kSteps - i) / kSteps, y = size * 0.45 + i * size * 0.87 / kSteps;
        b.box("red_concrete", -half, half, y, y + size * 0.87 / kSteps, -0.03, 0.03);
        if (i > 0 && i + 1 < kSteps) {
            b.box("white_concrete", -half + size * 0.14, half - size * 0.14, y, y + size * 0.87 / kSteps, -0.035, 0.035);
        }
    }
    if (man) {
        b.box("black_concrete", -0.05, 0.05, size * 0.62, size * 0.9, -0.04, 0.04).box("black_concrete", 0.02, 0.2, size * 0.6, size * 0.68, -0.04, 0.04);
    }
    return b.box("gray_concrete", -0.03, 0.03, 0, size * 0.5, -0.02, 0.02).box("gray_concrete", -0.3, 0.3, 0, 0.04, -0.2, 0.2).done();
}

Model stop_board() {
    return Build("stop board").box("white_concrete", -0.03, 0.03, 0.7, 2.1, -0.03, 0.03).tipped("red_concrete", 0, 2.35, 0, 0.6, 0.6, 0.06, 0)
        .box("white_concrete", -0.2, 0.2, 2.31, 2.39, -0.04, 0.04).done();
}

// Lies along z from its foot, so that it can be raised by pitching it.
Model ladder_of(std::string name, std::string_view block, double length, double width) {
    Build b(std::move(name));
    b.box(block, width / 2 - 0.07, width / 2, -0.05, 0.05, 0, length).box(block, -width / 2, -width / 2 + 0.07, -0.05, 0.05, 0, length);
    const int rungs = static_cast<int>(length / 0.75);
    for (int i = 0; i < rungs; ++i) {
        b.box(block, -width / 2, width / 2, -0.03, 0.03, 0.4 + i * 0.75, 0.47 + i * 0.75);
    }
    return b.done();
}

Model hose() { return Build("hose").box("red_wool", -0.06, 0.06, 0.01, 0.12, 0, 1).box("yellow_wool", -0.062, 0.062, 0.03, 0.09, 0.2, 0.3).done(); }

// Water in an arc, from the nozzle forwards.
Model jet() {
    Build b("water jet");
    constexpr int kPieces = 9;
    for (int i = 0; i < kPieces; ++i) {
        const auto arc = [](double t) { return 1.5 * t - 1.35 * t * t; };
        const double t = static_cast<double>(i) / kPieces, u = (i + 1.0) / kPieces, z0 = t * 6.5, z1 = u * 6.5, y0 = 4 * arc(t), y1 = 4 * arc(u);
        const double wide = 0.07 + 0.03 * i;
        b.tipped(i % 2 == 0 ? "light_blue_stained_glass" : "white_stained_glass", 0, (y0 + y1) / 2, (z0 + z1) / 2, wide, wide, std::hypot(z1 - z0, y1 - y0) + 0.08, -std::atan2(y1 - y0, z1 - z0) * 180 / std::numbers::pi);
    }
    return b.done();
}

Model stretcher(bool taken) {
    Build b(taken ? "stretcher with someone" : "stretcher");
    b.wide("white_wool", 0.62, 0.72, 0.84, -0.95, 0.95).wide("orange_concrete", 0.7, 0.64, 0.72, -1.0, 1.0)
        .box("iron_block", -0.28, -0.23, 0.1, 0.66, -0.75, -0.7).box("iron_block", 0.23, 0.28, 0.1, 0.66, -0.75, -0.7)
        .box("iron_block", -0.28, -0.23, 0.1, 0.66, 0.7, 0.75).box("iron_block", 0.23, 0.28, 0.1, 0.66, 0.7, 0.75)
        .box("black_concrete", -0.31, -0.2, 0, 0.12, -0.8, -0.65).box("black_concrete", 0.2, 0.31, 0, 0.12, -0.8, -0.65)
        .box("black_concrete", -0.31, -0.2, 0, 0.12, 0.65, 0.8).box("black_concrete", 0.2, 0.31, 0, 0.12, 0.65, 0.8);
    if (taken) {
        b.wide("light_blue_wool", 0.5, 0.84, 1.08, -0.85, 0.45).wide("white_wool", 0.5, 0.84, 0.93, 0.45, 0.93).wide("brown_terracotta", 0.24, 0.93, 1.13, 0.52, 0.78);
    }
    return b.done();
}

Model puff(int number) {
    static constexpr std::array<std::string_view, 3> kGreys{"gray_stained_glass", "light_gray_stained_glass", "white_stained_glass"};
    const double size = 0.8 + number * 0.55;
    Build b("smoke " + std::to_string(number));
    const std::string_view grey = kGreys[static_cast<std::size_t>(number)];
    return b.turned(grey, 0, 0, 0, size, size * 0.8, size, 20).turned(grey, size * 0.4, size * 0.3, size * 0.2, size * 0.7, size * 0.65, size * 0.7, 55)
        .turned(grey, -size * 0.35, size * 0.15, -size * 0.3, size * 0.75, size * 0.6, size * 0.75, 75).done();
}

Model litter_bin(bool burning) {
    Build b(burning ? "smoking bin" : "bin");
    b.wide("green_terracotta", 0.62, 0, 0.9, -0.31, 0.31);
    return (burning ? b.wide("coal_block", 0.64, 0.8, 0.96, -0.32, 0.32).wide("shroomlight", 0.3, 0.9, 0.98, -0.15, 0.15)
                    : b.wide("green_concrete", 0.68, 0.9, 1.0, -0.34, 0.34).box("black_concrete", -0.3, 0.3, 0.06, 0.2, -0.36, -0.28))
        .done();
}

Model dark_signals(bool boulevard_ns, bool boulevard_ew) {
    Build b("signals out " + std::to_string(boulevard_ns) + std::to_string(boulevard_ew));
    const double a = streets::half_road(boulevard_ns) + 1, c = streets::half_road(boulevard_ew) + 1;
    for (const int sx : {-1, 1}) {
        for (const int sz : {-1, 1}) {
            const double x = sx * a - 0.5, z = sz * c - 0.5;
            b.box("black_concrete", x - 0.02, x + 1.02, 2.98, 6.02, z - 0.02, z + 1.02);
        }
    }
    return b.done();
}

}  // namespace

int kind_named(const Fleet& fleet, std::string_view name) {
    const auto found = std::ranges::find(fleet.kinds, name, &VehicleKind::name);
    return found == fleet.kinds.end() ? -1 : static_cast<int>(found - fleet.kinds.begin());
}

ServiceFleet add_services(Fleet& fleet) {
    const auto add = [&](Model model) {
        fleet.models.push_back(std::move(model));
        return static_cast<std::uint16_t>(fleet.models.size() - 1);
    };
    constexpr std::uint16_t anywhere = only(Way::freeway) | only(Way::paved) | only(Way::street) | only(Way::boulevard);
    // They only come when they are sent, so none has a weight.
    const auto kind = [&](std::initializer_list<std::string_view> names, auto model, double length, double width, double height, double wheelbase, double speed) {
        for (const std::string_view name : names) {
            const int known = kind_named(fleet, name);
            if (known >= 0 && fleet.kinds[static_cast<std::size_t>(known)].uses(Way::street) && !fleet.kinds[static_cast<std::size_t>(known)].is_long()) {
                return known;
            }
        }
        fleet.kinds.push_back({std::string(*names.begin()), length, width, height, wheelbase, speed, 0, anywhere, {add(model())}});
        return static_cast<int>(fleet.kinds.size()) - 1;
    };
    ServiceFleet out{};
    ServiceKinds& k = out.kinds;
    k.police = kind_named(fleet, "police car");
    k.ambulance = kind_named(fleet, "ambulance");
    k.fire_engine = kind({"fire appliance", "fire engine"}, fire_appliance, 6.9, 2.45, 2.8, 3.7, 15);
    k.rubbish_truck = kind({"rubbish truck", "garbage truck", "refuse truck"}, rubbish_truck, 6.9, 2.45, 2.95, 3.8, 12);
    k.sweeper = kind({"street sweeper", "sweeper"}, sweeper, 4, 1.85, 2.2, 2.4, 8);
    k.post_van = kind({"post van", "mail van"}, post_van, 4.8, 2.05, 2.15, 3.1, 14);
    k.works_truck = kind({"works truck", "road works truck"}, works_truck, 6, 2.35, 2.5, 3.6, 13);
    k.tow_truck = kind({"tow truck", "recovery truck"}, tow_truck, 6.8, 2.35, 2.5, 4.1 - 0.3, 13);
    k.plough = kind({"snow plough"}, plough, 6.6, 2.6, 2.75, 3.5, 11);
    k.guard = kind_named(fleet, "mounted guard");
    if (k.guard < 0) {
        const std::string armour = "head=iron_helmet;chest=iron_chestplate;legs=iron_leggings;feet=iron_boots;hand=iron_spear";
        fleet.kinds.push_back({"mounted guard", 2.6, 1.4, 2.4, 1.3, 2.2, 0, only(Way::old_town), {}, 0, 0,
                               {{Crew::Role::walks_ahead, {"horse|variant=white", "horse|variant=gray", "horse|variant=dark_brown"}, 0, 0},
                                {Crew::Role::rider, {"mannequin|variant=wide/steve;" + armour, "mannequin|variant=wide/kai;" + armour, "mannequin|variant=slim/makena;" + armour}}}});
        k.guard = static_cast<int>(fleet.kinds.size()) - 1;
    }

    ServiceProps& p = out.props;
    p.blue_light = add(roof_lamp("blue light", "blue_concrete"));
    p.amber_light = add(roof_lamp("amber light", "orange_concrete"));
    p.cone = add(cone());
    p.barrier = add(barrier());
    p.works_sign = add(triangle("works ahead", 1.1, true));
    p.triangle = add(triangle("warning triangle", 0.55, false));
    p.stop_board = add(stop_board());
    p.ladder = add(ladder_of("ladder", "birch_planks", 6, 0.6));
    p.long_ladder = add(ladder_of("fire ladder", "iron_block", 11, 0.8));
    p.hose = add(hose());
    p.jet = add(jet());
    p.stretcher = add(stretcher(false));
    p.patient = add(stretcher(true));
    for (int i = 0; i < 3; ++i) {
        p.smoke[static_cast<std::size_t>(i)] = add(puff(i));
    }
    p.burning_bin = add(litter_bin(true));
    p.bin = add(litter_bin(false));
    p.sacks = add(Build("rubbish sacks").turned("black_wool", 0, 0.25, 0, 0.5, 0.5, 0.45, 15).turned("gray_wool", 0.42, 0.2, 0.15, 0.42, 0.4, 0.4, 50).turned("black_wool", 0.15, 0.6, 0.05, 0.4, 0.3, 0.4, 70).done());
    p.parcel = add(Build("parcel").wide("oak_planks", 0.5, 0, 0.36, -0.2, 0.2).wide("white_concrete", 0.08, 0, 0.37, -0.205, 0.205).done());
    p.barrow = add(Build("wheelbarrow").wide("green_concrete", 0.6, 0.35, 0.65, -0.4, 0.5).wide("moss_block", 0.5, 0.6, 0.85, -0.3, 0.4).box("stripped_spruce_wood", 0.26, 0.32, 0.4, 0.46, -1.1, -0.4)
                       .box("stripped_spruce_wood", -0.32, -0.26, 0.4, 0.46, -1.1, -0.4).box("gray_concrete", 0.24, 0.3, 0, 0.4, -0.4, -0.34).box("gray_concrete", -0.3, -0.24, 0, 0.4, -0.4, -0.34).wheel(0, 0.6, 0.1, 0.45).done());
    p.roller = add(Build("roller").wide("yellow_concrete", 1.3, 0.6, 1.2, -1.3, 0.3).wide("black_concrete", 0.5, 1.2, 1.5, -0.6, -0.1).wide("yellow_concrete", 0.12, 0.5, 1.0, 0.3, 1.1)
                       .box("black_concrete", -0.6, -0.54, 1.2, 2.2, -1.2, -1.1).box("black_concrete", 0.54, 0.6, 1.2, 2.2, -1.2, -1.1).box("black_concrete", -0.6, -0.54, 1.2, 2.2, 0.1, 0.2).box("black_concrete", 0.54, 0.6, 1.2, 2.2, 0.1, 0.2)
                       .wide("yellow_concrete", 1.4, 2.2, 2.3, -1.3, 0.3).tipped("gray_concrete", 0, 0.5, 1.1, 1.3, 0.78, 0.78, 0).tipped("gray_concrete", 0, 0.5, 1.1, 1.28, 0.78, 0.78, 45).axle(-0.8, 1.4, 1.0).done());
    p.heap = add(Build("heap of asphalt").turned("coal_block", 0, 0.12, 0, 1.4, 0.24, 1.2, 10).turned("black_concrete", 0, 0.33, 0, 0.95, 0.22, 0.8, 40).turned("coal_block", 0, 0.5, 0, 0.45, 0.16, 0.45, 15).done());
    p.gondola = add(Build("window cleaners' gondola").wide("light_gray_concrete", 2.6, -0.12, 0, -0.45, 0.45).wide("yellow_concrete", 2.6, 0.9, 1.0, 0.4, 0.45).wide("yellow_concrete", 2.6, 0.9, 1.0, -0.45, -0.4)
                        .wide("yellow_concrete", 2.6, 0, 0.25, -0.45, -0.41).wide("yellow_concrete", 2.6, 0, 0.25, 0.41, 0.45)
                        .box("yellow_concrete", -1.3, -1.22, 0, 1.0, -0.45, 0.45).box("yellow_concrete", 1.22, 1.3, 0, 1.0, -0.45, 0.45)
                        .box("gray_concrete", -1.28, -1.24, 1, 30, -0.02, 0.02).box("gray_concrete", 1.24, 1.28, 1, 30, -0.02, 0.02).box("light_blue_concrete", 0.7, 1.0, 0, 0.35, -0.15, 0.15).done());
    p.broom_cart = add(Build("sweeper's cart").wide("green_concrete", 0.55, 0.25, 1.0, -0.3, 0.3).wide("black_concrete", 0.6, 1.0, 1.06, -0.33, 0.33).box("stripped_spruce_wood", 0.2, 0.25, 0.3, 1.7, 0.32, 0.37)
                           .tipped("hay_block", 0.22, 0.25, 0.35, 0.35, 0.25, 0.1, 0).wide("gray_concrete", 0.5, 0.95, 1.0, -0.6, -0.3).wheel(0.32, -0.1, 0.07, 0.45).wheel(-0.32, -0.1, 0.07, 0.45).done());
    p.letters = add(Build("post trolley").wide("yellow_concrete", 0.5, 0.3, 0.9, -0.25, 0.25).wide("white_concrete", 0.42, 0.86, 0.95, -0.2, 0.2).wide("gray_concrete", 0.45, 1.0, 1.05, -0.5, -0.45)
                        .box("gray_concrete", -0.22, -0.18, 0.3, 1.0, -0.48, -0.44).box("gray_concrete", 0.18, 0.22, 0.3, 1.0, -0.48, -0.44).wheel(0.28, 0, 0.06, 0.4).wheel(-0.28, 0, 0.06, 0.4).done());
    for (const bool ns : {false, true}) {
        for (const bool ew : {false, true}) {
            p.dark_signals[ns][ew] = add(dark_signals(ns, ew));
        }
    }
    return out;
}

}  // namespace services
