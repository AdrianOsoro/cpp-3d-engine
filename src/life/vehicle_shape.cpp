#include "life/vehicle_shape.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace {

constexpr float f(double v) { return static_cast<float>(v); }
// Two squares of this share of the diameter, an eighth of a turn apart, fill a circle best.
constexpr double kSquareInCircle = 0.75;

bool same(const ModelPart& a, const ModelPart& b) {
    return a.block == b.block && a.shines == b.shines &&
           std::array{a.x, a.y, a.z, a.width, a.height, a.length, a.qx, a.qy, a.qz, a.qw} == std::array{b.x, b.y, b.z, b.width, b.height, b.length, b.qx, b.qy, b.qz, b.qw};
}

Model shining(Shape& shape) {
    Model model = shape.done();
    for (ModelPart& part : model.parts) {
        part.shines = true;
    }
    return model;
}

}  // namespace

Shape& Shape::box(std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1) {
    model_.parts.push_back({std::string(block), f(x0), f(y0), f(z0), f(x1 - x0), f(y1 - y0), f(z1 - z0)});
    return *this;
}

Shape& Shape::pair(std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1) {
    box(block, x0, x1, y0, y1, z0, z1);
    return box(block, -x1, -x0, y0, y1, z0, z1);
}

// The part is turned about its lowest corner, so start from where that corner ends up.
Shape& Shape::turned(std::string_view block, double x, double y, double z, double width, double height, double length, int axis, double degrees) {
    const double angle = degrees * std::numbers::pi / 180, c = std::cos(angle), s = std::sin(angle);
    double cx = width / 2, cy = height / 2, cz = length / 2;
    if (axis == 0) {
        std::tie(cy, cz) = std::pair(cy * c - cz * s, cy * s + cz * c);
    } else if (axis == 1) {
        std::tie(cz, cx) = std::pair(cz * c - cx * s, cz * s + cx * c);
    } else {
        std::tie(cx, cy) = std::pair(cx * c - cy * s, cx * s + cy * c);
    }
    std::array<float, 3> q{};
    q[static_cast<std::size_t>(axis)] = f(std::sin(angle / 2));
    model_.parts.push_back({std::string(block), f(x - cx), f(y - cy), f(z - cz), f(width), f(height), f(length), q[0], q[1], q[2], f(std::cos(angle / 2))});
    return *this;
}

Shape& Shape::tipped(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees) {
    return turned(block, x, y, z, width, height, length, 0, degrees);
}
Shape& Shape::leaning(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees) {
    return turned(block, x, y, z, width, height, length, 2, degrees);
}
Shape& Shape::facing(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees) {
    return turned(block, x, y, z, width, height, length, 1, degrees);
}

Shape& Shape::slope(std::string_view block, double x, double width, Line behind, Line ahead, double thickness, double raised, double shorter) {
    const double dz = ahead.z - behind.z, dy = ahead.y - behind.y, angle = std::atan2(-dy, dz);
    const double inwards = thickness / 2 - raised;
    return tipped(block, x, (behind.y + ahead.y) / 2 - std::cos(angle) * inwards, (behind.z + ahead.z) / 2 - std::sin(angle) * inwards, width, thickness,
                  std::hypot(dz, dy) - 2 * shorter, angle * 180 / std::numbers::pi);
}

Shape& Shape::plank(std::string_view block, double from_x, double from_z, double to_x, double to_z, double y0, double y1, double thickness) {
    const double dx = to_x - from_x, dz = to_z - from_z;
    return facing(block, (from_x + to_x) / 2, (y0 + y1) / 2, (from_z + to_z) / 2, thickness, y1 - y0, std::hypot(dx, dz), std::atan2(dx, dz) * 180 / std::numbers::pi);
}

Shape& Shape::axle(double z, double width, double diameter, std::string_view hub, double hub_share) {
    const double side = diameter * kSquareInCircle, hub_side = diameter * hub_share;
    tipped(vehicle_blocks::kTyre, 0, diameter / 2, z, width, side, side, 0);
    tipped(vehicle_blocks::kTyre, 0, diameter / 2, z, width - 0.02, side, side, 45);
    return tipped(hub, 0, diameter / 2, z, width + 0.03, hub_side, hub_side, 22.5);
}

Shape& Shape::wheel(double x, double z, double width, double diameter, std::string_view tyre, std::string_view hub, double hub_share, double degrees) {
    const double side = diameter * kSquareInCircle;
    if (degrees != 0) {
        facing(tyre, x, diameter / 2, z, width, side, diameter * 0.96, degrees);
        return facing(hub, x, diameter / 2, z, width + 0.04, diameter * hub_share, diameter * hub_share, degrees);
    }
    tipped(tyre, x, diameter / 2, z, width, side, side, 0);
    tipped(tyre, x, diameter / 2, z, width - 0.02, side, side, 45);
    return tipped(hub, x, diameter / 2, z, width + 0.05, diameter * hub_share, diameter * hub_share, 22.5);
}

Shape& Shape::tube(std::string_view block, double x, double y, double z, double diameter, double length) {
    const double side = diameter * kSquareInCircle;
    leaning(block, x, y, z, side, side, length, 0);
    return leaning(block, x, y, z, side, side, length - 0.04, 45);
}

Shape& Shape::post(std::string_view block, double x, double z, double diameter, double y0, double y1) {
    const double side = diameter * kSquareInCircle;
    facing(block, x, (y0 + y1) / 2, z, side, y1 - y0, side, 0);
    return facing(block, x, (y0 + y1) / 2, z, side, y1 - y0 - 0.02, side, 45);
}

std::uint16_t Depot::add(Model model) {
    const auto known = std::ranges::find_if(fleet_.models, [&](const Model& m) { return std::ranges::equal(m.parts, model.parts, same); });
    if (known != fleet_.models.end()) {
        return static_cast<std::uint16_t>(known - fleet_.models.begin());
    }
    fleet_.models.push_back(std::move(model));
    return static_cast<std::uint16_t>(fleet_.models.size() - 1);
}

VehicleKind& Depot::kind(VehicleKind kind) {
    const bool sits_outside = kind.seat_x != 0 || kind.seat_y != 0 || kind.seat_z != 0;
    if (sits_outside) {
        // Models may be shared with other kinds, so the moved ones are new.
        const auto move = [&](std::uint16_t& look) {
            Model model = fleet_.models[look];
            for (ModelPart& part : model.parts) {
                part.x -= f(kind.seat_x);
                part.y -= f(kind.seat_y);
                part.z -= f(kind.seat_z);
            }
            look = add(std::move(model));
        };
        std::ranges::for_each(kind.looks, move);
        std::ranges::for_each(kind.open_doors, move);
        for (std::uint16_t& look : kind.shows.models) {
            if (look != kNoModel) {
                move(look);
            }
        }
    }
    fleet_.kinds.push_back(std::move(kind));
    return fleet_.kinds.back();
}

namespace {

constexpr double kProud = 0.045;  // how far a lit lamp stands out, so that it covers the dark one
constexpr double kDeep = 0.06;

void both(Shape& s, std::string_view block, const LampPlan& p, bool front, double y0, double y1) {
    if (front) {
        s.pair(block, p.x0, p.x1, y0, y1, p.front - kDeep, p.front + kProud);
    } else {
        s.pair(block, p.back_x0, p.back_x1, y0, y1, p.back - kProud, p.back + kDeep);
    }
}

}  // namespace

void Depot::rear_lamps(Shows& shows, const LampPlan& p) {
    using namespace vehicle_blocks;
    const double low = p.back_y0, high = p.back_y1, third = (high - low) / 3;
    Shape night("rear lamps"), brake("brake lamps");
    both(night, kTail, p, false, low, low + third);
    brake.pair(kShiningTail, p.back_x0 - 0.01, p.back_x1 + 0.01, low - 0.01, high + 0.01, p.back - kProud - 0.015, p.back + kDeep);
    if (shows[Show::night_lights] == kNoModel) {
        shows[Show::night_lights] = add(shining(night));
    }
    shows[Show::brake_lights] = add(shining(brake));
    for (const bool left : {true, false}) {
        Shape s(left ? "left rear signal" : "right rear signal");
        const double middle = (p.back_x0 + p.back_x1) / 2, x0 = left ? middle : -p.back_x1, x1 = left ? p.back_x1 : -middle;
        s.box(kShiningAmber, x0, x1, low, high, p.back - kProud - 0.03, p.back + kDeep);
        std::uint16_t& show = shows[left ? Show::left_signal : Show::right_signal];
        if (show == kNoModel) {
            show = add(shining(s));
        }
    }
}

void Depot::lamps(Shows& shows, const LampPlan& p) {
    using namespace vehicle_blocks;
    Shape night("head and rear lamps");
    both(night, kShiningLamp, p, true, p.y0, p.y1);
    both(night, kTail, p, false, p.back_y0, p.back_y0 + (p.back_y1 - p.back_y0) / 3);
    shows[Show::night_lights] = add(shining(night));
    for (const bool left : {true, false}) {
        Shape s(left ? "left signal" : "right signal");
        const double wide = std::min(0.16, p.x1 - p.x0), x0 = left ? p.x1 - wide : -p.x1;
        s.box(kShiningAmber, x0, x0 + wide, p.y0, p.y1, p.front - kDeep, p.front + kProud + 0.015);
        const double middle = (p.back_x0 + p.back_x1) / 2;
        s.box(kShiningAmber, left ? middle : -p.back_x1, left ? p.back_x1 : -middle, p.back_y0, p.back_y1, p.back - kProud - 0.03, p.back + kDeep);
        shows[left ? Show::left_signal : Show::right_signal] = add(shining(s));
    }
    rear_lamps(shows, p);
}

void Depot::flashing(Shows& shows, std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1) {
    constexpr double g = 0.02;
    Shape left("flash left"), right("flash right");
    left.box(block, x0 - g, x1 + g, y0, y1 + g, z0 - g, z1 + g);
    right.box(block, -x1 - g, -x0 + g, y0, y1 + g, z0 - g, z1 + g);
    shows[Show::flash_a] = add(shining(left));
    shows[Show::flash_b] = add(shining(right));
}

void Depot::beacon(Shows& shows, double x, double y0, double y1, double z) {
    Shape on("beacon");
    on.box(vehicle_blocks::kShiningAmber, x - 0.13, x + 0.13, y0, y1 + 0.02, z - 0.13, z + 0.13);
    shows[Show::flash_a] = add(shining(on));
}

void Depot::steering(Shows& shows, double half_track, double z, double width, double diameter) {
    constexpr double kTurned = 24;
    for (const bool left : {true, false}) {
        Shape s(left ? "wheels to the left" : "wheels to the right");
        for (const int side : {-1, 1}) {
            s.wheel(side * half_track, z, width, diameter, vehicle_blocks::kTyre, vehicle_blocks::kSteel, 0.4, left ? kTurned : -kTurned);
        }
        shows[left ? Show::wheels_left : Show::wheels_right] = add(s.done());
    }
}
