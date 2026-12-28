#include "life/transit_models.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <stdexcept>
#include <string>

#include "core/noise.hpp"
#include "country/atlas.hpp"

namespace transit {

namespace {

using std::string_view;

constexpr string_view kGlass = "black_concrete", kTyre = "coal_block", kLamp = "sea_lantern", kTail = "red_concrete", kFrame = "gray_concrete", kSteel = "light_gray_concrete";

struct Quaternion {
    double x, y, z, w;
};
Quaternion times(const Quaternion& a, const Quaternion& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
Spot turned(const Quaternion& q, const Spot& v) {
    const Quaternion r = times(times(q, {v.x, v.y, v.z, 0}), {-q.x, -q.y, -q.z, q.w});
    return {r.x, r.y, r.z};
}
enum class Axis : std::uint8_t { x, y, z };
Quaternion turn_about(Axis axis, double degrees) {
    const double half = degrees * std::numbers::pi / 360, s = std::sin(half);
    return {axis == Axis::x ? s : 0, axis == Axis::y ? s : 0, axis == Axis::z ? s : 0, std::cos(half)};
}

// x to the left, y up, z forward; y = 0 is what the vehicle stands on.
class Build {
public:
    explicit Build(std::string name) { model_.name = std::move(name); }

    Build& box(string_view block, double x0, double x1, double y0, double y1, double z0, double z1) { return part(block, {x0, y0, z0}, x1 - x0, y1 - y0, z1 - z0, {0, 0, 0, 1}); }
    Build& wide(string_view block, double width, double y0, double y1, double z0, double z1) { return box(block, -width / 2, width / 2, y0, y1, z0, z1); }
    Build& both(string_view block, double x0, double x1, double y0, double y1, double z0, double z1) { return box(block, x0, x1, y0, y1, z0, z1).box(block, -x1, -x0, y0, y1, z0, z1); }
    // Turned about its own middle.
    Build& turned_box(string_view block, const Spot& middle, double width, double height, double length, const Quaternion& q) {
        const Spot corner = turned(q, {-width / 2, -height / 2, -length / 2});
        return part(block, {middle.x + corner.x, middle.y + corner.y, middle.z + corner.z}, width, height, length, q);
    }
    // A round bar along z : two boxes, one turned by an eighth.
    Build& tube(string_view block, double x, double y, double z0, double z1, double diameter) {
        const double side = diameter * 0.776;
        turned_box(block, {x, y, (z0 + z1) / 2}, side, side, z1 - z0, {0, 0, 0, 1});
        return turned_box(block, {x, y, (z0 + z1) / 2}, side, side, z1 - z0 - 0.02, turn_about(Axis::z, 45));
    }
    Build& drum(string_view block, double x, double z, double y0, double y1, double diameter) {
        const double side = diameter * 0.79;
        turned_box(block, {x, (y0 + y1) / 2, z}, side, y1 - y0, side, {0, 0, 0, 1});
        turned_box(block, {x, (y0 + y1) / 2, z}, side, y1 - y0 - 0.02, side, turn_about(Axis::y, 30));
        return turned_box(block, {x, (y0 + y1) / 2, z}, side, y1 - y0 - 0.04, side, turn_about(Axis::y, 60));
    }
    Build& axle(double z, double width, double diameter) {
        const double side = diameter * 0.776;
        turned_box(kTyre, {0, diameter / 2, z}, width, side, side, {0, 0, 0, 1});
        return turned_box(kTyre, {0, diameter / 2, z}, width - 0.02, side, side, turn_about(Axis::x, 45));
    }
    Model done() { return std::move(model_); }

private:
    Build& part(string_view block, const Spot& corner, double width, double height, double length, const Quaternion& q) {
        const auto f = [](double v) { return static_cast<float>(v); };
        model_.parts.push_back({std::string(block), f(corner.x), f(corner.y), f(corner.z), f(width), f(height), f(length), f(q.x), f(q.y), f(q.z), f(q.w)});
        return *this;
    }
    Model model_;
};

// The same model with its nose pointing where its left side was.
Model sideways(const Model& model) {
    const Quaternion q = turn_about(Axis::y, 90);
    Model out{model.name + " sideways", model.parts};
    for (ModelPart& p : out.parts) {
        const Spot corner = turned(q, {p.x, p.y, p.z});
        const Quaternion r = times(q, {p.qx, p.qy, p.qz, p.qw});
        const auto f = [](double v) { return static_cast<float>(v); };
        p.x = f(corner.x);
        p.y = f(corner.y);
        p.z = f(corner.z);
        p.qx = f(r.x);
        p.qy = f(r.y);
        p.qz = f(r.z);
        p.qw = f(r.w);
    }
    return out;
}

// ---- On rails. Heights are those of src/country/train.hpp: floors 2 above the ballast, roofs 6. ----

constexpr double kTrainWidth = 4.7, kTrainFloor = 2, kTrainRoof = 5.7;
constexpr double kRailTop = 0.5;
constexpr double kDoor = 1.5, kDoorTop = 4.4;

struct Paint {
    string_view name, body, band, roof;
};
constexpr std::array<Paint, kTrainLiveries> kExpressPaint{Paint{"blue", "white_concrete", "blue_concrete", "light_gray_concrete"}, Paint{"red", "white_concrete", "red_concrete", "light_gray_concrete"},
                                                          Paint{"cyan", "light_gray_concrete", "cyan_concrete", "gray_concrete"}};
constexpr std::array<Paint, kTrainLiveries> kLocalPaint{Paint{"yellow", "yellow_concrete", "blue_concrete", "light_gray_concrete"}, Paint{"lime", "lime_concrete", "white_concrete", "light_gray_concrete"},
                                                        Paint{"orange", "orange_concrete", "white_concrete", "gray_concrete"}};
constexpr std::array<Paint, kTrainLiveries> kMetroPaint{Paint{"red", "white_concrete", "red_concrete", "light_gray_concrete"}, Paint{"green", "white_concrete", "green_concrete", "light_gray_concrete"},
                                                        Paint{"orange", "light_gray_concrete", "orange_concrete", "gray_concrete"}};

void bogies(Build& b, double at) {
    for (const double z : {at, -at}) {
        b.wide("polished_deepslate", 2.6, kRailTop + 0.35, kTrainFloor - 0.25, z - 1.5, z + 1.5);
        for (const double wheel : {z - 1, z + 1}) {
            b.turned_box("polished_blackstone", {0, kRailTop + 0.5, wheel}, 2.4, 0.78, 0.78, {0, 0, 0, 1});
            b.turned_box("polished_blackstone", {0, kRailTop + 0.5, wheel}, 2.38, 0.78, 0.78, turn_about(Axis::x, 45));
        }
    }
}

// The body of a coach between two planes, with a strip of windows and doors that stand a little proud.
void coach_body(Build& b, const Paint& paint, double z0, double z1, const std::vector<double>& doors) {
    b.wide(kFrame, kTrainWidth - 0.4, kTrainFloor - 0.5, kTrainFloor, z0 + 0.3, z1 - 0.3);
    b.wide(paint.body, kTrainWidth, kTrainFloor - 0.1, kTrainFloor + 1.05, z0, z1);
    b.wide(kGlass, kTrainWidth - 0.1, kTrainFloor + 1.05, kTrainFloor + 2.35, z0 + 0.05, z1 - 0.05);
    b.wide(paint.body, kTrainWidth, kTrainFloor + 2.35, kTrainRoof - 0.45, z0, z1);
    b.wide(paint.band, kTrainWidth + 0.06, kTrainFloor + 0.35, kTrainFloor + 0.75, z0 + 0.1, z1 - 0.1);
    b.wide(paint.roof, kTrainWidth - 0.9, kTrainRoof - 0.45, kTrainRoof, z0 + 0.1, z1 - 0.1);
    for (const double z : doors) {
        b.wide(paint.band, kTrainWidth + 0.1, kTrainFloor, kDoorTop, z - kDoor / 2, z + kDoor / 2);
        b.wide(kGlass, kTrainWidth + 0.14, kTrainFloor + 1.1, kDoorTop - 0.3, z - kDoor / 2 + 0.25, z + kDoor / 2 - 0.25);
    }
}

Model railcar(std::string name, const Paint& paint, double length, double wheels, const std::vector<double>& doors) {
    Build b(std::move(name));
    const double h = length / 2;
    coach_body(b, paint, -h + 0.45, h - 0.45, doors);
    bogies(b, wheels);
    b.wide("black_wool", 2.6, kTrainFloor, kTrainRoof - 0.9, -h, h);  // the bellows at both ends
    b.wide(kFrame, 2.2, kTrainRoof, kTrainRoof + 0.3, -2.2, 2.2);
    return b.done();
}

// Doors slid open: the bright inside shows, and the leaves stand beside the opening.
Model open_doors(std::string name, string_view leaf, double width, double floor, double top, const std::vector<double>& doors, int side) {
    Build b(std::move(name));
    const double x = side * width / 2;
    for (const double z : doors) {
        b.box("light_gray_concrete", std::min(x, x + side * 0.1), std::max(x, x + side * 0.1), floor, top, z - kDoor / 2, z + kDoor / 2);
        b.box("sea_lantern", std::min(x, x + side * 0.12), std::max(x, x + side * 0.12), top - 0.35, top, z - kDoor / 2, z + kDoor / 2);
        b.box("gray_concrete", std::min(x, x + side * 0.14), std::max(x, x + side * 0.14), floor, floor + 0.12, z - kDoor / 2, z + kDoor / 2);
        for (const double way : {-1.0, 1.0}) {
            const double at = z + way * kDoor * 0.75;
            b.box(leaf, std::min(x + side * 0.1, x + side * 0.2), std::max(x + side * 0.1, x + side * 0.2), floor, top, at - kDoor / 4, at + kDoor / 4);
        }
    }
    return b.done();
}

Model express_head(const Paint& paint) {
    Build b(std::format("express head {}", paint.name));
    const std::vector<double> doors{-7.5};
    coach_body(b, paint, -9.55, 4.2, doors);
    // The nose comes down in steps, with a sloping windscreen.
    b.wide(paint.body, kTrainWidth - 0.1, kTrainFloor - 0.4, kTrainFloor + 1.4, 4.2, 7.6);
    b.wide(paint.body, kTrainWidth - 0.5, kTrainFloor - 0.6, kTrainFloor + 0.7, 7.6, 9.2);
    b.wide(paint.body, kTrainWidth - 1.3, kTrainFloor - 0.6, kTrainFloor + 0.3, 9.2, 10);
    b.wide(paint.band, kTrainWidth, kTrainFloor + 0.35, kTrainFloor + 0.75, 4.1, 7.5);
    b.turned_box(kGlass, {0, kTrainFloor + 2.35, 5.4}, kTrainWidth - 0.7, 0.3, 3.4, turn_about(Axis::x, 36));
    b.turned_box(paint.body, {0, kTrainFloor + 2.05, 5.1}, kTrainWidth - 0.3, 0.5, 3.3, turn_about(Axis::x, 36));
    b.turned_box(paint.body, {0, kTrainFloor + 0.95, 8.2}, kTrainWidth - 0.7, 0.5, 2.6, turn_about(Axis::x, 20));
    b.both(kLamp, 1.0, 1.6, kTrainFloor + 0.1, kTrainFloor + 0.4, 9.1, 9.3);
    b.both(kTail, 0.5, 0.9, kTrainFloor + 0.1, kTrainFloor + 0.3, 9.1, 9.28);
    bogies(b, 6.2);
    b.wide("black_wool", 2.6, kTrainFloor, kTrainRoof - 0.9, -10, -9.4);
    b.wide(kFrame, 1.6, kTrainRoof, kTrainRoof + 0.25, -8, -4);
    b.turned_box("iron_block", {0, kTrainRoof + 0.95, -5.4}, 0.12, 0.12, 2, turn_about(Axis::x, -40));
    b.wide("iron_block", 2.4, kTrainRoof + 1.5, kTrainRoof + 1.62, -6.3, -6.1);
    return b.done();
}

Model cab_car(std::string name, const Paint& paint, double length, double wheels, const std::vector<double>& doors, bool warning) {
    Model m = railcar(std::move(name), paint, length, wheels, doors);
    Build more("");
    const double h = length / 2;
    more.wide(paint.body, kTrainWidth - 0.1, kTrainFloor - 0.3, kTrainRoof - 0.5, h - 0.45, h - 0.05);
    more.wide(kGlass, kTrainWidth - 0.8, kTrainFloor + 1.1, kTrainFloor + 2.7, h - 0.2, h + 0.02);
    more.wide(warning ? "yellow_concrete" : paint.band, kTrainWidth - 0.6, kTrainFloor, kTrainFloor + 0.9, h - 0.2, h + 0.03);
    more.both(kLamp, 1.2, 1.7, kTrainFloor + 0.35, kTrainFloor + 0.7, h - 0.1, h + 0.08);
    more.both(kTail, 0.7, 1.1, kTrainFloor + 0.4, kTrainFloor + 0.65, h - 0.1, h + 0.07);
    more.wide("orange_concrete", 1.8, kTrainFloor + 2.75, kTrainFloor + 3.1, h - 0.2, h + 0.04);
    const Model front = more.done();
    m.parts.insert(m.parts.end(), front.parts.begin(), front.parts.end());
    return m;
}

Model diesel(string_view colour, string_view name) {
    Build b(std::format("diesel {}", name));
    b.wide("black_concrete", 3.6, kTrainFloor - 0.5, kTrainFloor + 0.2, -8.4, 8.4);
    b.wide(colour, 3.2, kTrainFloor + 0.2, kTrainFloor + 2.4, -8, 3.4);
    b.wide(kFrame, 2.6, kTrainFloor + 2.4, kTrainFloor + 2.8, -7.6, 3);
    b.wide(colour, 4.5, kTrainFloor + 0.1, kTrainFloor + 1.6, 3.4, 7);
    b.wide(kGlass, 4.4, kTrainFloor + 1.6, kTrainFloor + 2.7, 3.45, 7.05);
    b.wide(colour, 4.5, kTrainFloor + 2.7, kTrainFloor + 3.3, 3.3, 7.1);
    b.wide(colour, 3.6, kTrainFloor + 0.1, kTrainFloor + 1.4, 7, 8.3);
    b.wide("white_concrete", 3.26, kTrainFloor + 1.0, kTrainFloor + 1.3, -7.9, 3.4);
    b.both("iron_block", 1.9, 2.0, kTrainFloor + 1.1, kTrainFloor + 1.2, -8.2, 3.3);
    b.both("yellow_concrete", 1.62, 1.66, kTrainFloor + 0.3, kTrainFloor + 0.9, -7.9, -5);
    b.wide("polished_blackstone", 0.8, kTrainFloor + 2.8, kTrainFloor + 3.3, -2, -1.2);
    b.both(kLamp, 1.0, 1.5, kTrainFloor + 0.6, kTrainFloor + 0.95, 8.25, 8.38);
    b.both(kTail, 0.9, 1.3, kTrainFloor + 0.6, kTrainFloor + 0.85, -8.1, -7.98);
    bogies(b, 5.6);
    return b.done();
}

enum class Load : std::uint8_t { containers, tank, coal, timber, van, cars };
constexpr std::array<string_view, 6> kLoads{"containers", "tank", "coal", "timber", "van", "cars"};

Model wagon(Load load) {
    Build b(std::format("wagon {}", kLoads[static_cast<std::size_t>(load)]));
    b.wide("black_concrete", 3.4, kTrainFloor - 0.6, kTrainFloor - 0.1, -6.3, 6.3);
    b.wide("polished_blackstone", 0.5, kTrainFloor - 0.6, kTrainFloor - 0.2, -6.5, 6.5);
    const double y = kTrainFloor - 0.1;
    switch (load) {
        case Load::containers:
            b.wide("blue_terracotta", 3.7, y, y + 3, 0.15, 6.1).wide("orange_terracotta", 3.7, y, y + 3, -6.1, -0.15);
            for (double z = -5.4; z < 6; z += 1.8) {
                b.wide(z > 0 ? "light_blue_terracotta" : "red_terracotta", 3.76, y + 0.2, y + 2.8, z - 0.2, z + 0.2);
            }
            break;
        case Load::tank:
            b.tube("light_gray_concrete", 0, y + 1.7, -6, 6, 3.3).tube("red_concrete", 0, y + 1.7, -0.5, 0.5, 3.4);
            b.wide("iron_block", 1.0, y + 3.3, y + 3.6, -0.6, 0.6).wide("iron_block", 0.6, y + 3.25, y + 3.35, -5, 5);
            break;
        case Load::coal:
            b.both("brown_terracotta", 1.8, 2.0, y, y + 2, -6.2, 6.2).wide("brown_terracotta", 4, y, y + 2, 6, 6.2).wide("brown_terracotta", 4, y, y + 2, -6.2, -6);
            b.wide("coal_block", 3.7, y, y + 1.8, -6, 6).wide("coal_block", 2.4, y + 1.8, y + 2.3, -5, -1).wide("coal_block", 2.4, y + 1.8, y + 2.4, 0.6, 5);
            break;
        case Load::timber:
            for (const double x : {-1.2, 0.0, 1.2}) {
                b.box("spruce_log[axis=z]", x - 0.55, x + 0.55, y, y + 1.1, -6, 6);
            }
            b.both("oak_log[axis=z]", 0.05, 1.15, y + 1.1, y + 2.2, -5.8, 5.7).wide("spruce_log[axis=z]", 1.1, y + 2.2, y + 3.2, -5.9, 5.9);
            for (const double z : {-5.0, 0.0, 5.0}) {
                b.both("iron_block", 1.8, 1.95, y, y + 2.6, z - 0.1, z + 0.1);
            }
            break;
        case Load::van:
            b.wide("red_terracotta", 4, y, y + 3.1, -6.2, 6.2).wide("light_gray_concrete", 3.4, y + 3.1, y + 3.45, -6.2, 6.2).wide("brown_terracotta", 4.08, y + 0.2, y + 2.7, -1.6, 1.6);
            b.wide("polished_blackstone", 4.12, y + 2.7, y + 2.85, -3.4, 3.4);
            break;
        case Load::cars:
            b.wide("iron_block", 3.8, y + 2.1, y + 2.25, -6.2, 6.2);
            for (const double z : {-6.0, 0.0, 6.0}) {
                b.both("iron_block", 1.8, 1.95, y, y + 2.2, z - 0.12, z + 0.12);
            }
            {
                constexpr std::array<string_view, 4> kPaints{"red_concrete", "white_concrete", "blue_concrete", "yellow_concrete"};
                for (std::size_t i = 0; i < kPaints.size(); ++i) {
                    const double z = i % 2 == 0 ? 3 : -3, up = i < 2 ? 0.1 : 2.3;
                    b.wide(kPaints[i], 1.9, y + up + 0.15, y + up + 0.8, z - 2, z + 2).wide(kGlass, 1.7, y + up + 0.8, y + up + 1.3, z - 1.3, z + 0.8);
                }
            }
            break;
    }
    bogies(b, 4.4);
    return b.done();
}

constexpr double kExpressHead = 20, kExpressCar = 18, kLocalCar = 18, kMetroCar = 15, kDiesel = 17, kWagon = 13, kTramCar = 9;
const std::vector<double> kExpressHeadDoors{-7.5}, kExpressDoors{-6.6, 6.6}, kLocalDoors{-4.5, 4.5}, kMetroDoors{-4.8, 0, 4.8}, kTramDoors{0};

// A tram runs on the street, so its floor is low.
constexpr double kTramWidth = 2.5, kTramFloor = 0.45, kOldTram = 13.6, kSingleTram = 15;
const std::vector<double> kOldTramDoors{-0.9, 0.9}, kSingleTramDoors{5.4, 0, -5.4};

// Three sections of these; the ends slope.
Model tram_section(bool cab) {
    constexpr string_view white = "white_concrete", green = "lime_concrete", dark = "green_concrete";
    Build b(std::format("tram modern {}", cab ? "cab" : "middle"));
    b.wide(white, kTramWidth, 0.2, 1.15, -4.2, cab ? 4.1 : 4.2).wide(kGlass, kTramWidth - 0.06, 1.15, 2.45, -4.2, cab ? 3.9 : 4.2).wide(white, kTramWidth, 2.45, 2.85, -4.2, cab ? 3.7 : 4.2);
    b.wide(green, kTramWidth + 0.04, 0.2, 0.62, -4.2, cab ? 4.0 : 4.2).wide(dark, kTramWidth + 0.05, 0.62, 0.7, -4.2, cab ? 4.0 : 4.2).wide(kFrame, 1.6, 2.85, 3.15, -2.4, 1.8);
    b.wide("black_wool", 1.9, 0.3, 2.65, -4.5, cab ? -4.1 : 4.5);
    for (const double z : {-2.4, 2.1}) {
        b.wide(white, kTramWidth + 0.02, 1.1, 2.5, z - 0.14, z + 0.14).wide(kTyre, 2.0, 0.02, 0.45, z - 0.9, z + 0.9);
    }
    b.wide(green, kTramWidth + 0.06, kTramFloor, 2.45, -kDoor / 2, kDoor / 2).wide(kGlass, kTramWidth + 0.08, 0.7, 2.3, -kDoor / 2 + 0.12, -0.04).wide(kGlass, kTramWidth + 0.08, 0.7, 2.3, 0.04, kDoor / 2 - 0.12);
    if (cab) {
        b.wide(white, kTramWidth - 0.2, 0.25, 1.1, 4.0, 4.4).turned_box(kGlass, {0, 1.8, 4.0}, kTramWidth - 0.25, 1.5, 0.16, turn_about(Axis::x, -22)).wide(green, kTramWidth - 0.24, 0.3, 0.5, 4.3, 4.43);
        b.both(kLamp, 0.65, 1.05, 0.72, 0.92, 4.3, 4.44).both(kTail, 0.45, 0.6, 0.72, 0.88, 4.3, 4.43);
    } else {
        b.turned_box("iron_block", {0, 3.55, -0.5}, 0.1, 0.1, 1.6, turn_about(Axis::x, -38)).wide("iron_block", 1.6, 4.05, 4.15, -1.2, -1.05);
    }
    return b.done();
}

// Green below, cream above, a curved roof, and the way in at the middle, where the floor is lower.
Model old_tram() {
    constexpr string_view green = "green_terracotta", cream = "smooth_sandstone", roof = "light_gray_concrete", wood = "brown_terracotta";
    Build b("tram old");
    b.wide(green, kTramWidth, 0.45, 1.4, -6.5, 6.5).wide(kGlass, kTramWidth - 0.1, 1.4, 2.3, -6.5, 6.5).wide(cream, kTramWidth, 2.3, 2.7, -6.6, 6.6).wide(cream, kTramWidth + 0.03, 1.32, 1.46, -6.5, 6.5);
    b.wide(roof, 2.2, 2.7, 2.9, -6.6, 6.6).wide(roof, 1.4, 2.9, 3.05, -6.3, 6.3).wide(wood, 2.0, 0.2, 0.5, -6.3, 6.3);
    for (const double z : {-5.4, -4.2, -3.0, 3.0, 4.2, 5.4}) {
        b.wide(cream, kTramWidth + 0.01, 1.4, 2.35, z - 0.09, z + 0.09);
    }
    for (const double z : {-1.9, 0.0, 1.9}) {
        b.wide(green, kTramWidth + 0.02, 0.4, 2.35, z - 0.14, z + 0.14);
    }
    for (const double way : {-1.0, 1.0}) {
        const double z = way * 6.5;
        // Rounded ends, a big lamp, and a bar that catches whoever does not look.
        b.wide(green, 2.0, 0.5, 1.4, std::min(z, z + way * 0.3), std::max(z, z + way * 0.3)).wide(kGlass, 1.9, 1.4, 2.25, std::min(z, z + way * 0.22), std::max(z, z + way * 0.22));
        b.wide(cream, 2.0, 2.25, 2.7, std::min(z, z + way * 0.28), std::max(z, z + way * 0.28)).wide(kLamp, 0.36, 0.85, 1.2, std::min(z, z + way * 0.36), std::max(z, z + way * 0.36));
        b.wide(kFrame, 2.1, 0.2, 0.36, std::min(z, z + way * 0.38), std::max(z, z + way * 0.38)).wide(kTyre, 1.9, 0.02, 0.5, way * 3.9 - 1.1, way * 3.9 + 1.1);
    }
    b.turned_box("iron_block", {0, 3.5, -1.8}, 0.08, 0.08, 3.6, turn_about(Axis::x, 17));
    return b.done();
}

Model single_tram() {
    constexpr string_view white = "white_concrete", green = "green_concrete", gold = "yellow_concrete";
    Build b("tram single");
    b.wide(green, kTramWidth, 0.3, 1.2, -7.2, 7.2).wide(kGlass, kTramWidth - 0.06, 1.2, 2.35, -7.2, 7.2).wide(white, kTramWidth, 2.35, 2.85, -7.2, 7.2).wide(gold, kTramWidth + 0.03, 1.12, 1.24, -7.2, 7.2);
    b.wide(kFrame, 1.7, 2.85, 3.15, 1.5, 4.2).wide(kFrame, 1.7, 2.85, 3.15, -5.2, -2.6);
    for (const double z : {-3.6, -1.9, 1.9, 3.6}) {
        b.wide(white, kTramWidth + 0.01, 1.2, 2.4, z - 0.1, z + 0.1);
    }
    for (const double z : kSingleTramDoors) {
        b.wide(kSteel, kTramWidth + 0.05, kTramFloor, 2.4, z - kDoor / 2, z + kDoor / 2).wide(kGlass, kTramWidth + 0.07, 0.8, 2.25, z - 0.55, z - 0.05).wide(kGlass, kTramWidth + 0.07, 0.8, 2.25, z + 0.05, z + 0.55);
    }
    for (const double way : {-1.0, 1.0}) {
        const double z = way * 7.2;
        b.wide(green, 2.2, 0.35, 1.2, std::min(z, z + way * 0.25), std::max(z, z + way * 0.25)).wide(kGlass, 2.2, 1.2, 2.3, std::min(z, z + way * 0.15), std::max(z, z + way * 0.15)).wide(white, 2.2, 2.3, 2.85, std::min(z, z + way * 0.1), std::max(z, z + way * 0.1));
        b.both(kLamp, 0.6, 0.95, 0.6, 0.88, std::min(z, z + way * 0.3), std::max(z, z + way * 0.3)).wide(kTyre, 1.9, 0.02, 0.5, way * 4.2 - 1.1, way * 4.2 + 1.1);
    }
    b.turned_box("iron_block", {0, 3.5, 0}, 0.1, 0.1, 1.6, turn_about(Axis::x, -38)).wide("iron_block", 1.6, 4.0, 4.1, -0.7, -0.55);
    return b.done();
}

// A number in lit bars on a black board, readable from in front, `at` ahead of the middle and `high` above the ground.
// With `both_ends` there is another one at the back.
Model route_sign(std::string name, int number, double at, double high, bool both_ends) {
    // Which of the seven bars: top, upper left, upper right, middle, lower left, lower right, bottom.
    static constexpr std::array<std::array<bool, 7>, 10> kBars{{{true, true, true, false, true, true, true}, {false, false, true, false, false, true, false}, {true, false, true, true, true, false, true}, {true, false, true, true, false, true, true},
                                                                {false, true, true, true, false, true, false}, {true, true, false, true, false, true, true}, {true, true, false, true, true, true, true}, {true, false, true, false, false, true, false},
                                                                {true, true, true, true, true, true, true}, {true, true, true, true, false, true, true}}};
    constexpr double kTall = 0.44, kWide = 0.24, kStroke = 0.06, kApart = 0.36;
    const std::string digits = std::to_string(number);
    Build b(std::move(name));
    for (const double way : both_ends ? std::vector{1.0, -1.0} : std::vector{1.0}) {
        const auto flat_box = [&](string_view block, double x, double y, double width, double height, double from, double to) {
            // x counts to the reader's right; whoever looks at the front sees the vehicle's left there.
            b.box(block, way * x - width / 2, way * x + width / 2, high + y - height / 2, high + y + height / 2, std::min(way * from, way * to), std::max(way * from, way * to));
        };
        flat_box("black_concrete", 0, 0, 0.3 + kApart * static_cast<double>(digits.size()), 0.6, at - 0.12, at);
        for (std::size_t i = 0; i < digits.size(); ++i) {
            const double x = (static_cast<double>(i) - (static_cast<double>(digits.size()) - 1) / 2) * kApart;
            const auto& bars = kBars[static_cast<std::size_t>(digits[i] - '0')];
            for (std::size_t bar = 0; bar < bars.size(); ++bar) {
                if (!bars[bar]) {
                    continue;
                }
                const bool level = bar == 0 || bar == 3 || bar == 6;
                const double y = bar == 0 ? kTall / 2 : bar == 6 ? -kTall / 2 : bar == 3 ? 0 : bar < 3 ? kTall / 4 : -kTall / 4;
                const double side = level ? 0 : bar == 1 || bar == 4 ? -kWide / 2 : kWide / 2;
                flat_box(kLamp, x + side, y, level ? kWide + kStroke : kStroke, level ? kStroke : kTall / 2, at, at + 0.03);
            }
        }
    }
    return b.done();
}

// ---- On the road ----

constexpr double kBusLength = 9.4, kBusWidth = 2.5;
const std::vector<double> kBusDoors{3.5, -0.2};

// `x0` and `x1` count from the middle towards the pavement.
void kerbside(Build& b, string_view block, double x0, double x1, double y0, double y1, double z0, double z1) {
    if (kKerbSide > 0) {
        b.box(block, -x1, -x0, y0, y1, z0, z1);  // the right is at -x
    } else {
        b.box(block, x0, x1, y0, y1, z0, z1);
    }
}

Model city_bus(string_view paint, string_view trim, string_view name) {
    Build b(std::format("city bus {}", name));
    b.wide(paint, kBusWidth, 0.3, 1.25, -4.7, 4.7).wide(kGlass, kBusWidth - 0.06, 1.25, 2.4, -4.66, 4.72).wide(paint, kBusWidth, 2.4, 2.85, -4.7, 4.65);
    b.wide(trim, kBusWidth + 0.03, 0.75, 1.0, -4.72, 4.6).wide("white_concrete", 2.2, 2.85, 3.0, -4, -0.6).wide(kFrame, 1.7, 2.85, 3.15, 0.4, 2.4);
    for (const double z : {-3.2, -1.7, 1.4, 2.4}) {
        b.wide(paint, kBusWidth + 0.02, 1.2, 2.45, z - 0.09, z + 0.09);
    }
    for (const double z : kBusDoors) {
        kerbside(b, kSteel, kBusWidth / 2 - 0.1, kBusWidth / 2 + 0.05, 0.35, 2.4, z - 0.65, z + 0.65);
        kerbside(b, kGlass, kBusWidth / 2 - 0.1, kBusWidth / 2 + 0.07, 0.6, 2.25, z - 0.5, z - 0.05);
        kerbside(b, kGlass, kBusWidth / 2 - 0.1, kBusWidth / 2 + 0.07, 0.6, 2.25, z + 0.05, z + 0.5);
    }
    b.wide("orange_concrete", 1.7, 2.45, 2.75, 4.6, 4.76);
    kerbside(b, "orange_concrete", 0, kBusWidth / 2 + 0.03, 2.48, 2.75, 1.6, 2.9);
    b.both(kTyre, 1.27, 1.45, 1.6, 2.1, 4.5, 4.7);  // mirrors
    b.axle(2.5, 2.54, 0.9).axle(-2.6, 2.54, 0.9);
    b.both(kLamp, 0.8, 1.15, 0.55, 0.8, 4.65, 4.74).both(kTail, 0.9, 1.15, 0.6, 1.1, -4.74, -4.65);
    return b.done();
}

// Folded back against the side, with a lit step inside.
Model bus_doors_open(std::string name, double width, double floor, double top, const std::vector<double>& doors) {
    Build b(std::move(name));
    const double x = width / 2;
    for (const double z : doors) {
        kerbside(b, kSteel, x, x + 0.09, floor, top, z - 0.65, z + 0.65);
        kerbside(b, kLamp, x, x + 0.11, top - 0.25, top, z - 0.6, z + 0.6);
        kerbside(b, "yellow_concrete", x, x + 0.12, floor, floor + 0.12, z - 0.6, z + 0.6);
        for (const double way : {-1.0, 1.0}) {
            kerbside(b, kGlass, x + 0.05, x + 0.6, floor + 0.05, top, z + way * 0.68 - 0.04, z + way * 0.68 + 0.04);
        }
    }
    return b.done();
}

// ---- Level crossings ----

// The arm lies along +z from its pivot, so that pitching the model lifts it.
Model barrier_arm() {
    Build b("barrier arm");
    for (int i = 0; i < 6; ++i) {
        b.wide(i % 2 == 0 ? "red_concrete" : "white_concrete", 0.12, -0.08, 0.1, i * 0.7, (i + 1) * 0.7);
    }
    return b.wide("polished_deepslate", 0.4, -0.2, 0.25, -0.9, -0.1).wide(kLamp, 0.14, 0.1, 0.24, 3.9, 4.1).done();
}
Model crossing_post() {
    return Build("crossing post").wide("smooth_stone", 0.5, 0, 0.3, -0.25, 0.25).wide(kSteel, 0.18, 0, 3.2, -0.09, 0.09)
        .turned_box("white_concrete", {0, 3.1, 0.12}, 1.5, 0.2, 0.06, turn_about(Axis::z, 35)).turned_box("white_concrete", {0, 3.1, 0.13}, 1.5, 0.2, 0.06, turn_about(Axis::z, -35))
        .wide("black_concrete", 1.1, 2.1, 2.6, 0.06, 0.16).done();
}
Model crossing_lamp(int side) {
    return Build(std::format("crossing lamp {}", side)).box("redstone_block", side == 0 ? 0.12 : -0.46, side == 0 ? 0.46 : -0.12, 2.18, 2.52, 0.14, 0.2).done();
}

// ---- In the air ----

struct PlanePaint {
    string_view name, body, tail, stripe;
};
constexpr std::array<PlanePaint, kPlaneLiveries> kAirlines{PlanePaint{"blue", "white_concrete", "blue_concrete", "blue_concrete"}, PlanePaint{"orange", "white_concrete", "orange_concrete", "orange_concrete"},
                                                           PlanePaint{"green", "white_concrete", "green_concrete", "lime_concrete"}};

// A narrow jet of 27 blocks, 22 from tip to tip; it stands on its wheels at y = 0.
Model jet(const PlanePaint& p) {
    Build b(std::format("airliner {}", p.name));
    constexpr double y = 3.1, r = 3.1;
    b.tube(p.body, 0, y, -8.5, 9.5, r).tube(p.body, 0, y - 0.1, 9.5, 11.6, r * 0.82).tube(p.body, 0, y - 0.25, 11.6, 13, r * 0.5);
    b.tube(p.body, 0, y + 0.35, -11.5, -8.5, r * 0.75).tube(p.body, 0, y + 0.7, -13.4, -11.5, r * 0.42);
    b.wide(kGlass, r + 0.03, y + 0.15, y + 0.55, -8, 9).wide(p.stripe, r + 0.04, y - 0.35, y - 0.05, -8.4, 9.4);
    b.turned_box(kGlass, {0, y + 0.75, 11.1}, 1.7, 0.5, 1.2, turn_about(Axis::x, 25));
    for (const int left : {-1, 1}) {
        // Swept wings that rise a little towards their tips.
        const Quaternion wing = times(turn_about(Axis::z, left * 4), turn_about(Axis::y, left * 24));
        b.turned_box(kSteel, {left * 5.6, y - 0.75, -1.4}, 11.4, 0.22, 2.6, wing);
        b.turned_box(kSteel, {left * 3.2, y - 0.92, -0.3}, 5.4, 0.26, 3.6, wing);
        b.box(p.tail, left * 10.6 - 0.1, left * 10.6 + 0.1, y - 0.3, y + 0.9, -4.7, -3.6);
        b.tube(p.stripe, left * 4.3, y - 1.65, -0.8, 2.2, 1.5).tube("black_concrete", left * 4.3, y - 1.65, 2.15, 2.3, 1.2);
        b.turned_box(kSteel, {left * 2.7, y + 0.9, -11.9}, 4.8, 0.16, 1.5, turn_about(Axis::y, left * 24));
        b.box("black_concrete", left * 1.5 - 0.25, left * 1.5 + 0.25, 0, 0.8, -1.9, -0.7);
        b.box(kSteel, left * 1.5 - 0.1, left * 1.5 + 0.1, 0.6, 2, -1.4, -1.2);
        b.box(left > 0 ? "red_concrete" : "lime_concrete", left * 10.9 - 0.12, left * 10.9 + 0.12, y - 0.1, y + 0.1, -4.2, -3.9);
    }
    b.turned_box(p.tail, {0, y + 3.3, -11.7}, 0.26, 4.2, 2.6, turn_about(Axis::x, -28));
    b.wide("black_concrete", 0.5, 0, 0.7, 9.2, 9.9).wide(kSteel, 0.2, 0.5, 2, 9.45, 9.65);
    b.box(kSteel, r / 2 - 0.02, r / 2 + 0.06, y - 0.6, y + 1, 8.2, 9.2);
    return b.done();
}

Model light_plane(string_view paint, string_view name, bool floats) {
    Build b(std::format("{} {}", floats ? "seaplane" : "propeller plane", name));
    const double y = floats ? 1.9 : 1.35;
    b.wide(paint, 1.2, y - 0.5, y + 0.4, -1.2, 2.6).wide(paint, 0.9, y - 0.3, y + 0.35, -3.2, -1.2).wide(paint, 0.55, y - 0.1, y + 0.3, -4.8, -3.2);
    b.wide(kGlass, 1.1, y + 0.4, y + 1.05, -1, 1.1).wide(paint, 1.16, y + 1.05, y + 1.15, -1.1, 0.9);
    b.wide("white_concrete", 10.6, y + 1.12, y + 1.28, -0.8, 0.9).both(paint, 4.6, 5.32, y + 1.1, y + 1.3, -0.82, 0.92);
    b.wide("white_concrete", 3.4, y + 0.15, y + 0.27, -4.8, -3.9).turned_box(paint, {0, y + 1, -4.4}, 0.14, 1.6, 1, turn_about(Axis::x, -20));
    b.wide("black_concrete", 0.3, y - 0.2, y + 0.1, 2.6, 2.85).turned_box("dark_oak_planks", {0, y - 0.05, 2.8}, 2.4, 0.16, 0.05, turn_about(Axis::z, 35));
    for (const int left : {-1, 1}) {
        b.turned_box(kSteel, {left * 1.5, y + 0.45, 0.1}, 2.2, 0.08, 0.12, turn_about(Axis::z, left * 38));
    }
    if (floats) {
        b.both("light_gray_concrete", 0.9, 1.6, -0.25, 0.45, -2.2, 2.3).both("light_gray_concrete", 1.0, 1.5, 0, 0.45, 2.3, 3);
        b.both(kSteel, 1.1, 1.25, 0.4, y - 0.4, -1, -0.85).both(kSteel, 1.1, 1.25, 0.4, y - 0.4, 1.1, 1.25).wide(kSteel, 2.4, y - 0.6, y - 0.48, -1, -0.85).wide(kSteel, 2.4, y - 0.6, y - 0.48, 1.1, 1.25);
    } else {
        b.both("black_concrete", 0.85, 1.05, 0, 0.5, 0.45, 0.95).both(kSteel, 0.6, 1.0, 0.4, 0.52, 0.62, 0.78).wide("black_concrete", 0.18, 0, 0.36, 2.1, 2.45);
        b.wide(kSteel, 0.1, 0.3, y - 0.4, 2.2, 2.32).wide(kSteel, 1.9, 0.5, y - 0.4, 0.62, 0.78);
    }
    return b.done();
}

Model glider_model() {
    Build b("glider");
    constexpr double y = 0.75;
    b.wide("white_concrete", 0.75, y - 0.4, y + 0.35, -1, 2.2).wide("white_concrete", 0.5, y - 0.2, y + 0.3, 2.2, 3).wide("white_concrete", 0.4, y - 0.1, y + 0.3, -3.2, -1).wide("white_concrete", 0.26, y + 0.02, y + 0.28, -5.2, -3.2);
    b.wide(kGlass, 0.64, y + 0.35, y + 0.75, -0.1, 1.7).wide("black_concrete", 0.2, 0, 0.35, 0.1, 0.5);
    for (const int left : {-1, 1}) {
        b.turned_box("white_concrete", {left * 4.2, y + 0.45, -0.4}, 8, 0.12, 0.85, turn_about(Axis::z, left * 3)).turned_box("red_concrete", {left * 7.4, y + 0.62, -0.4}, 1.5, 0.13, 0.86, turn_about(Axis::z, left * 3));
    }
    return b.box("red_concrete", -0.08, 0.08, y + 0.1, y + 1.5, -5.4, -4.6).wide("white_concrete", 2.6, y + 1.42, y + 1.52, -5.4, -4.8).done();
}

Model helicopter_body(string_view paint, string_view trim, string_view name) {
    Build b(std::format("helicopter {}", name));
    b.wide(paint, 1.9, 0.6, 1.5, -1.6, 1.6).wide(kGlass, 1.8, 0.75, 2.2, 1.0, 2.4).wide(kGlass, 1.86, 1.5, 2.2, -1.2, 1.1).wide(paint, 1.9, 2.2, 2.6, -1.9, 1.5);
    b.wide(trim, 1.94, 1.1, 1.3, -1.6, 1.2).wide(paint, 1.1, 2.6, 2.95, -1.6, 0.6).wide(paint, 0.6, 1.7, 2.3, -5.6, -1.6).wide(paint, 1.5, 1.0, 2.2, -2.2, -1.6);
    b.turned_box(trim, {0, 2.7, -5.6}, 0.16, 1.9, 0.9, turn_about(Axis::x, -25)).wide(paint, 1.9, 1.95, 2.07, -5.2, -4.7).turned_box("black_concrete", {0.25, 2.5, -5.7}, 0.06, 1.7, 0.16, turn_about(Axis::x, 30));
    b.both(kFrame, 1.05, 1.17, 0, 0.12, -1.8, 2).both(kFrame, 0.9, 1.1, 0.1, 0.7, -1, -0.88).both(kFrame, 0.9, 1.1, 0.1, 0.7, 1, 1.12).wide(kFrame, 0.2, 2.9, 3.3, -0.4, -0.2);
    return b.wide(kLamp, 0.4, 0.6, 0.76, 1.9, 2.2).box(kTail, -0.1, 0.1, 3.5, 3.65, -5.95, -5.8).done();
}
Model rotor_model() { return Build("rotor").wide("black_concrete", 0.3, -0.03, 0.05, -4.9, 4.9).wide("black_concrete", 9.8, -0.03, 0.05, -0.15, 0.15).wide(kFrame, 0.5, -0.1, 0.16, -0.25, 0.25).done(); }

constexpr std::array<std::array<string_view, 2>, kBalloonLiveries> kCloths{{{"red_wool", "yellow_wool"}, {"blue_wool", "white_wool"}, {"purple_wool", "orange_wool"}, {"lime_wool", "white_wool"}}};
Model balloon_model(int livery) {
    Build b(std::format("balloon {}", livery));
    const auto [a, c] = kCloths[static_cast<std::size_t>(livery)];
    // The basket is open; people stand in it.
    b.both("stripped_spruce_wood", 1.0, 1.15, 0.05, 1.1, -1.15, 1.15).wide("stripped_spruce_wood", 2.0, 0.05, 1.1, 1.0, 1.15).wide("stripped_spruce_wood", 2.0, 0.05, 1.1, -1.15, -1.0).wide("spruce_planks", 2.2, 0, 0.12, -1.1, 1.1);
    b.both("brown_wool", 0.97, 1.19, 1.05, 1.18, -1.19, 1.19).wide("brown_wool", 2.0, 1.05, 1.18, 0.97, 1.19).wide("brown_wool", 2.0, 1.05, 1.18, -1.19, -0.97);
    for (const double x : {-1.05, 1.05}) {
        for (const double z : {-1.05, 1.05}) {
            b.box("dark_oak_planks", x - 0.04, x + 0.04, 1.1, 4.4, z - 0.04, z + 0.04);
        }
    }
    b.wide("iron_block", 0.6, 3.1, 3.5, -0.3, 0.3).wide("glowstone", 0.3, 3.5, 4.0, -0.15, 0.15);
    // Rings of cloth, wider and then narrower again.
    constexpr std::array<std::array<double, 3>, 8> kRings{{{4.2, 5.4, 3.4}, {5.4, 6.6, 5.4}, {6.6, 8.0, 7.6}, {8.0, 9.6, 9.4}, {9.6, 12.2, 10.6}, {12.2, 13.8, 9.6}, {13.8, 15.0, 7.4}, {15.0, 15.8, 4.4}}};
    for (std::size_t i = 0; i < kRings.size(); ++i) {
        b.drum(i % 2 == 0 ? a : c, 0, 0, kRings[i][0], kRings[i][1], kRings[i][2]);
    }
    return b.done();
}

// Seen from far below: smaller than life, so that it looks high.
Model high_flyer() {
    Build b("distant airliner");
    b.wide("white_concrete", 0.55, 0, 0.55, -3, 3).wide("white_concrete", 0.35, 0.05, 0.45, 3, 3.7).turned_box("red_concrete", {0, 0.9, -2.7}, 0.1, 1, 0.7, turn_about(Axis::x, -28));
    for (const int left : {-1, 1}) {
        b.turned_box("light_gray_concrete", {left * 1.7, 0.15, -0.3}, 3.4, 0.1, 0.9, turn_about(Axis::y, left * 28)).turned_box("light_gray_concrete", {left * 0.8, 0.4, -2.8}, 1.4, 0.08, 0.5, turn_about(Axis::y, left * 28));
        // The trail is thin at first, then spreads.
        b.box("white_stained_glass", left * 0.8 - 0.12, left * 0.8 + 0.12, 0, 0.24, -13, -4).box("white_stained_glass", left * 0.8 - 0.24, left * 0.8 + 0.24, -0.1, 0.35, -30, -13);
    }
    return b.done();
}

// ---- On the water; the ship's line lies at the surface. ----

Model ferry_model(string_view paint, string_view name) {
    Build b(std::format("ferry {}", name));
    // Hull with a pointed bow, a closed deck of cabins, an open deck with benches, a bridge and a funnel.
    b.wide(paint, 7, -1, 0.9, -11, 6).wide("white_concrete", 7.1, 0.9, 1.3, -11, 6);
    for (const int left : {-1, 1}) {
        b.turned_box(paint, {left * 1.95, -0.05, 8.6}, 0.6, 1.9, 6.4, turn_about(Axis::y, -left * 29)).turned_box("white_concrete", {left * 1.95, 1.15, 8.6}, 0.64, 0.5, 6.4, turn_about(Axis::y, -left * 29));
    }
    b.wide(paint, 0.9, -1, 1.45, 10.8, 11.7).wide("spruce_planks", 6.6, 0.8, 1.0, 5.5, 8).wide("spruce_planks", 4, 0.8, 1.0, 8, 9.6).wide("spruce_planks", 1.8, 0.8, 1.0, 9.6, 11);
    b.wide("white_concrete", 5.6, 1.0, 1.9, -8.5, 4).wide(kGlass, 5.5, 1.9, 2.9, -8.4, 3.9).wide("white_concrete", 6.4, 2.9, 3.3, -9.5, 4.8);
    for (const double z : {-7.0, -4.5, -2.0, 0.5, 3.0}) {
        b.wide("white_concrete", 5.62, 1.8, 3, z - 0.3, z + 0.3);
    }
    b.both("oak_planks", 1.2, 1.7, 3.7, 3.85, -7, -0.6).wide("oak_planks", 0.6, 3.7, 3.85, -7, -0.6).both("iron_block", 3.1, 3.18, 4.2, 4.3, -9.4, 1).wide("iron_block", 6.3, 4.2, 4.3, -9.45, -9.37);
    b.wide("white_concrete", 3.6, 3.3, 4.2, 1.2, 4.2).wide(kGlass, 3.5, 4.2, 5, 1.3, 4.3).wide("white_concrete", 4, 5, 5.3, 1, 4.5);
    b.wide(paint, 1.4, 3.3, 5.9, -8.9, -7.4).wide("black_concrete", 1.44, 5.5, 5.9, -8.92, -7.38).wide("iron_block", 0.12, 5.3, 8, 2.4, 2.52).wide("red_concrete", 0.05, 7.2, 7.9, 1.3, 2.4);
    b.both("orange_concrete", 2.85, 3.05, 1.7, 2.3, -10, -9.4).wide("spruce_planks", 6.6, 0.88, 1.0, -11, -8.5);
    return b.done();
}

Model river_boat_model(string_view paint, string_view name) {
    Build b(std::format("river boat {}", name));
    b.wide(paint, 4.4, -0.6, 0.55, -8, 5.4).wide("white_concrete", 4.5, 0.55, 0.8, -8, 5.4).wide("oak_planks", 4.2, 0.5, 0.62, -7.8, 5.6);
    for (const int left : {-1, 1}) {
        b.turned_box(paint, {left * 1.2, -0.02, 7.2}, 0.45, 1.15, 4.2, turn_about(Axis::y, -left * 28));
    }
    b.wide("oak_planks", 2.4, 0.5, 0.62, 5.4, 7.4).wide(kGlass, 3.5, 0.8, 2.3, -6.2, 2.2).wide("white_concrete", 3.8, 2.3, 2.5, -6.8, 2.8).wide("white_concrete", 3.54, 0.6, 1.1, -6.3, 2.3);
    for (const double z : {-4.2, -2.1, 0.0}) {
        b.wide("white_concrete", 3.56, 1, 2.4, z - 0.12, z + 0.12);
    }
    return b.wide("white_concrete", 2, 0.6, 1.5, 2.8, 4.4).wide(kGlass, 1.9, 1.5, 2.4, 2.9, 4.5).wide(paint, 2.2, 2.4, 2.6, 2.6, 4.7).wide("iron_block", 0.1, 2.5, 4, -6.5, -6.4).wide("yellow_concrete", 0.04, 3.4, 3.95, -7.4, -6.5).done();
}

// Rows of seats inside a coach, on both sides of the aisle; players look out of the windows.
std::vector<Spot> rows(double y, double x, double from, double to, double every) {
    std::vector<Spot> seats;
    for (double z = from; z <= to; z += every) {
        seats.push_back({x, y, z});
        seats.push_back({-x, y, z});
    }
    return seats;
}

Consist craft(const Fleet& fleet, const std::string& name, double length, double span, double floor, std::vector<Spot> seats, double door) {
    Car c{look_named(fleet, name), 0, length, span, length * 0.5, floor, {door}, kNoLook, kNoLook, std::move(seats)};
    c.attitude = Car::Attitude::banks;
    c.sideways = look_named(fleet, name + " sideways");
    return {{std::move(c)}};
}

Consist coupled(std::vector<Car> cars) {
    double total = 0;
    for (const Car& car : cars) {
        total += car.length;
    }
    double front = total / 2;
    for (Car& car : cars) {
        car.ahead = front - car.length / 2;
        front -= car.length;
    }
    return {std::move(cars)};
}

}  // namespace

double Consist::length() const {
    double total = 0;
    for (const Car& car : cars) {
        total += car.length;
    }
    return total;
}

std::uint16_t look_named(const Fleet& fleet, string_view name) {
    const auto found = std::ranges::find(fleet.models, name, &Model::name);
    if (found == fleet.models.end()) {
        throw std::invalid_argument(std::format("there is no model called {}", name));
    }
    return static_cast<std::uint16_t>(found - fleet.models.begin());
}

void add_transit_models(Fleet& fleet) {
    const auto add = [&](Model model) {
        // Whoever made one of this name before has the better one.
        if (std::ranges::find(fleet.models, model.name, &Model::name) == fleet.models.end()) {
            fleet.models.push_back(std::move(model));
        }
    };
    const auto add_banking = [&](const Model& model) {
        add(model);
        add(sideways(model));
    };
    for (const Paint& p : kExpressPaint) {
        add(express_head(p));
        add(railcar(std::format("express car {}", p.name), p, kExpressCar, 6.2, kExpressDoors));
    }
    for (const Paint& p : kLocalPaint) {
        add(cab_car(std::format("local cab {}", p.name), p, kLocalCar, 6.2, kLocalDoors, true));
        add(railcar(std::format("local car {}", p.name), p, kLocalCar, 6.2, kLocalDoors));
    }
    for (const Paint& p : kMetroPaint) {
        add(cab_car(std::format("metro cab {}", p.name), p, kMetroCar, 5.2, kMetroDoors, false));
        add(railcar(std::format("metro car {}", p.name), p, kMetroCar, 5.2, kMetroDoors));
    }
    for (const auto& [name, doors] : {std::pair{"express head", kExpressHeadDoors}, {"express car", kExpressDoors}, {"local", kLocalDoors}, {"metro", kMetroDoors}}) {
        for (const int side : {-1, 1}) {
            add(open_doors(std::format("{} doors open {}", name, side), kSteel, kTrainWidth + 0.14, kTrainFloor, kDoorTop, doors, side));
        }
    }
    add(diesel("orange_concrete", "orange"));
    add(diesel("green_concrete", "green"));
    for (std::size_t i = 0; i < kLoads.size(); ++i) {
        add(wagon(static_cast<Load>(i)));
    }
    add(tram_section(true));
    add(tram_section(false));
    add(old_tram());
    add(single_tram());
    for (const int side : {-1, 1}) {
        add(open_doors(std::format("tram modern doors open {}", side), kSteel, kTramWidth + 0.08, kTramFloor, 2.45, kTramDoors, side));
        add(open_doors(std::format("tram old doors open {}", side), "brown_terracotta", kTramWidth + 0.06, 0.5, 2.3, kOldTramDoors, side));
        add(open_doors(std::format("tram single doors open {}", side), kSteel, kTramWidth + 0.08, kTramFloor, 2.4, kSingleTramDoors, side));
    }
    for (const int route : kTramRoutes) {
        add(route_sign(std::format("route {} old", route), route, 6.86, 2.62, true));
        add(route_sign(std::format("route {} single", route), route, 7.42, 2.62, true));
        add(route_sign(std::format("route {} modern", route), route, 3.95, 2.72, false));
    }
    for (int line = 1; line <= kBusLines; ++line) {
        add(route_sign(std::format("route {} bus", line), line, 4.86, 2.62, false));
    }
    for (const auto& [paint, trim, name] : {std::tuple{"red_concrete", "white_concrete", "red"}, {"green_concrete", "yellow_concrete", "green"}, {"light_blue_concrete", "white_concrete", "blue"}, {"orange_concrete", "black_concrete", "orange"}}) {
        const std::string whole = std::format("city bus {}", name);
        add(city_bus(paint, trim, name));
        // Its weight is 0: it only comes where a line needs it.
        fleet.kinds.push_back({whole, kBusLength, kBusWidth + 0.06, 3.15, 5.1, 10, 0, static_cast<std::uint16_t>(only(Way::street) | only(Way::boulevard)), {look_named(fleet, whole)}});
    }
    add(bus_doors_open("city bus doors open", kBusWidth + 0.1, 0.35, 2.4, kBusDoors));
    add(bus_doors_open("coach doors open", kBusWidth + 0.1, 0.4, 2.7, {4.3}));
    add(barrier_arm());
    add(crossing_post());
    add(crossing_lamp(0));
    add(crossing_lamp(1));
    for (const PlanePaint& p : kAirlines) {
        add_banking(jet(p));
    }
    for (const auto& [paint, name] : {std::pair{"red_concrete", "red"}, {"yellow_concrete", "yellow"}, {"blue_concrete", "blue"}}) {
        add_banking(light_plane(paint, name, false));
    }
    add_banking(light_plane("yellow_concrete", "yellow", true));
    add_banking(glider_model());
    for (const auto& [paint, trim, name] : {std::tuple{"red_concrete", "white_concrete", "red"}, {"white_concrete", "blue_concrete", "white"}, {"blue_concrete", "yellow_concrete", "blue"}}) {
        add(helicopter_body(paint, trim, name));
    }
    add(rotor_model());
    for (int i = 0; i < kBalloonLiveries; ++i) {
        add(balloon_model(i));
    }
    add(high_flyer());
    add(ferry_model("blue_concrete", "blue"));
    add(ferry_model("red_concrete", "red"));
    add(river_boat_model("green_concrete", "green"));
    add(river_boat_model("brown_terracotta", "brown"));
    // Players sit on this; there is nothing to see.
    add(Build("seat").wide("glass", 0.02, 0, 0.02, -0.01, 0.01).done());
}

Consist express_train(const Fleet& fleet, int livery, int cars) {
    const std::string_view name = kExpressPaint[static_cast<std::size_t>(livery)].name;
    const Car head{look_named(fleet, std::format("express head {}", name)), 0, kExpressHead, kTrainWidth, 12.4, kTrainFloor, kExpressHeadDoors, look_named(fleet, "express head doors open 1"),
                   look_named(fleet, "express head doors open -1"), rows(kTrainFloor + 0.35, 1.5, -5, 3, 2)};
    const Car car{look_named(fleet, std::format("express car {}", name)), 0, kExpressCar, kTrainWidth, 12.4, kTrainFloor, kExpressDoors, look_named(fleet, "express car doors open 1"),
                  look_named(fleet, "express car doors open -1"), rows(kTrainFloor + 0.35, 1.5, -5, 5, 2)};
    std::vector<Car> all{head};
    all.insert(all.end(), static_cast<std::size_t>(std::max(0, cars - 2)), car);
    all.push_back(head);
    all.back().flipped = true;
    return coupled(std::move(all));
}

namespace {

Consist multiple_unit(const Fleet& fleet, std::string_view kind, std::string_view paint, double length, double base, const std::vector<double>& doors, int cars) {
    Car car{look_named(fleet, std::format("{} car {}", kind, paint)), 0, length, kTrainWidth, base, kTrainFloor, doors, look_named(fleet, std::format("{} doors open 1", kind)),
            look_named(fleet, std::format("{} doors open -1", kind)), rows(kTrainFloor + 0.35, 1.5, -length / 2 + 2.5, length / 2 - 2.5, 2)};
    std::vector<Car> all(static_cast<std::size_t>(cars), car);
    all.front().look = all.back().look = look_named(fleet, std::format("{} cab {}", kind, paint));
    all.back().flipped = true;
    return coupled(std::move(all));
}

}  // namespace

Consist local_train(const Fleet& fleet, int livery, int cars) { return multiple_unit(fleet, "local", kLocalPaint[static_cast<std::size_t>(livery)].name, kLocalCar, 12.4, kLocalDoors, cars); }
Consist metro_train(const Fleet& fleet, int livery, int cars) { return multiple_unit(fleet, "metro", kMetroPaint[static_cast<std::size_t>(livery)].name, kMetroCar, 10.4, kMetroDoors, cars); }

Consist tram(const Fleet& fleet, TramType type, int route) {
    const std::string name = type == TramType::old ? "old" : type == TramType::single ? "single" : "modern";
    const auto looks = [&](Car car) {
        car.open_left = look_named(fleet, std::format("tram {} doors open 1", name));
        car.open_right = look_named(fleet, std::format("tram {} doors open -1", name));
        return car;
    };
    const std::uint16_t badge = route == 0 ? kNoLook : look_named(fleet, std::format("route {} {}", route, name));
    if (type != TramType::modern) {
        const bool old = type == TramType::old;
        Car car = looks({look_named(fleet, "tram " + name), 0, old ? kOldTram : kSingleTram, kTramWidth, old ? 7.8 : 8.4, kTramFloor, old ? kOldTramDoors : kSingleTramDoors, kNoLook, kNoLook, rows(kTramFloor + 0.35, 0.8, -4.8, 4.8, 1.2)});
        car.badge = badge;
        return coupled({std::move(car)});
    }
    std::vector<Car> all(3, looks({look_named(fleet, "tram modern middle"), 0, kTramCar, kTramWidth, 4.2, kTramFloor, kTramDoors, kNoLook, kNoLook, rows(kTramFloor + 0.35, 0.8, -3, 3, 1.5)}));
    all.front().look = all.back().look = look_named(fleet, "tram modern cab");
    all.front().badge = all.back().badge = badge;
    all.back().flipped = true;
    return coupled(std::move(all));
}

Consist freight_train(const Fleet& fleet, std::uint64_t seed, int wagons) {
    Rng rng(seed);
    std::vector<Car> all{{look_named(fleet, rng.chance(0.5) ? "diesel orange" : "diesel green"), 0, kDiesel, 4.5, 11.2, kTrainFloor, {}, kNoLook, kNoLook, {}}};
    // Wagons come in groups of one kind.
    while (static_cast<int>(all.size()) <= wagons) {
        const std::string name = std::format("wagon {}", kLoads[static_cast<std::size_t>(rng.pick(0, static_cast<int>(kLoads.size()) - 1))]);
        for (int n = rng.pick(1, 3); n > 0 && static_cast<int>(all.size()) <= wagons; --n) {
            all.push_back({look_named(fleet, name), 0, kWagon, 4.1, 8.8, kTrainFloor, {}, kNoLook, kNoLook, {}});
        }
    }
    return coupled(std::move(all));
}

Consist airliner(const Fleet& fleet, int livery) { return craft(fleet, std::format("airliner {}", kAirlines[static_cast<std::size_t>(livery)].name), 27, 22, 2.2, rows(2.4, 0.85, -6, 7, 1.6), 8.7); }
Consist propeller_plane(const Fleet& fleet, int livery) {
    static constexpr std::array<string_view, kPlaneLiveries> kNames{"red", "yellow", "blue"};
    return craft(fleet, std::format("propeller plane {}", kNames[static_cast<std::size_t>(livery)]), 7.8, 10.6, 0.9, {{0.3, 1.1, 0.4}, {-0.3, 1.1, 0.4}, {0, 1.1, -0.6}}, 0.3);
}
Consist glider(const Fleet& fleet) { return craft(fleet, "glider", 8.4, 16.4, 0.4, {{0, 0.5, 0.6}}, 0.6); }
Consist seaplane(const Fleet& fleet) { return craft(fleet, "seaplane yellow", 7.8, 10.6, 1.4, {{0.3, 1.65, 0.4}, {-0.3, 1.65, 0.4}, {0, 1.65, -0.6}}, 0.3); }
Consist helicopter(const Fleet& fleet, int livery) {
    static constexpr std::array<string_view, kPlaneLiveries> kNames{"red", "white", "blue"};
    Car c{look_named(fleet, std::format("helicopter {}", kNames[static_cast<std::size_t>(livery)])), 0, 8.4, 2.4, 4, 0.6, {0.3}, kNoLook, kNoLook, {{0.45, 0.8, 1.3}, {-0.45, 0.8, 1.3}, {0.5, 0.8, -0.3}, {-0.5, 0.8, -0.3}}};
    c.attitude = Car::Attitude::level;
    c.rotor = look_named(fleet, "rotor");
    c.rotor_y = 3.35;
    return {{std::move(c)}};
}
Consist balloon(const Fleet& fleet, int livery) {
    Car c{look_named(fleet, std::format("balloon {}", livery)), 0, 2.3, 2.3, 1, 0.12, {0}, kNoLook, kNoLook, {{0.5, 0.2, 0.5}, {-0.5, 0.2, 0.5}, {0.5, 0.2, -0.5}, {-0.5, 0.2, -0.5}}};
    c.attitude = Car::Attitude::steady;
    return {{std::move(c)}};
}
Consist distant_airliner(const Fleet& fleet) { return {{{look_named(fleet, "distant airliner"), 0, 7, 7, 3, 0, {}, kNoLook, kNoLook, {}}}}; }

Consist ferry(const Fleet& fleet, int livery) {
    std::vector<Spot> seats = rows(3.75, 1.45, -6.5, -1, 1.2);
    return {{{look_named(fleet, livery == 0 ? "ferry blue" : "ferry red"), 0, 22, 7.1, 12, 1, {-9.8}, kNoLook, kNoLook, std::move(seats)}}};
}
Consist river_boat(const Fleet& fleet, int livery) {
    return {{{look_named(fleet, livery == 0 ? "river boat green" : "river boat brown"), 0, 17, 4.5, 9, 0.6, {-7.2}, kNoLook, kNoLook, rows(0.9, 1.1, -5.4, 1.4, 1.3)}}};
}

}  // namespace transit
