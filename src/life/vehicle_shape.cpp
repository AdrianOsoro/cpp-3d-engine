#include "life/vehicle_shape.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

namespace {

constexpr float f(double v) { return static_cast<float>(v); }
// Two squares of this share of the diameter, an eighth of a turn apart, fill a circle best.
constexpr double kNarrow = 0.56, kFill = 0.79;  // the sides of the bars and of the square, for a circle of 1
constexpr double kLarge = 1.1;                 // from which width a circle gets the square
constexpr double kStep = 0.03;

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

// Blocks make a circle as pixels do: a lying and a standing bar, and for a large one a square that fills the corners.
Shape& Shape::disc(std::string_view block, double x, double y, double z, double width, double diameter) {
    const double narrow = diameter * kNarrow;
    tipped(block, x, y, z, width, narrow, diameter, 0);
    tipped(block, x, y, z, width - kStep, diameter, narrow, 0);
    if (diameter > kLarge) {
        tipped(block, x, y, z, width - 2 * kStep, diameter * kFill, diameter * kFill, 0);
    }
    return *this;
}

Shape& Shape::axle(double z, double width, double diameter, std::string_view hub, double hub_share) {
    disc(vehicle_blocks::kTyre, 0, diameter / 2, z, width, diameter);
    return tipped(hub, 0, diameter / 2, z, width + 0.03, diameter * hub_share, diameter * hub_share, 0);
}

Shape& Shape::open_axle(double z, double width, double diameter, double tyre, std::string_view hub, double hub_share) {
    for (const double side : {1.0, -1.0}) {
        disc(vehicle_blocks::kTyre, side * (width - tyre) / 2, diameter / 2, z, tyre, diameter);
        tipped(hub, side * (width - tyre) / 2, diameter / 2, z, tyre + 0.03, diameter * hub_share, diameter * hub_share, 0);
    }
    return *this;
}

Shape& Shape::wheel(double x, double z, double width, double diameter, std::string_view tyre, std::string_view hub, double hub_share, double degrees) {
    if (degrees != 0) {
        facing(tyre, x, diameter / 2, z, width, diameter * 0.72, diameter * 0.96, degrees);
        return facing(hub, x, diameter / 2, z, width + 0.04, diameter * hub_share, diameter * hub_share, degrees);
    }
    disc(tyre, x, diameter / 2, z, width, diameter);
    return tipped(hub, x, diameter / 2, z, width + 0.05, diameter * hub_share, diameter * hub_share, 0);
}

Shape& Shape::ring(std::string_view block, double z, double width, double diameter, double thickness, std::string_view hub) {
    constexpr int kSides = 8;
    const double middle = (diameter - thickness) / 2, side = diameter * std::tan(std::numbers::pi / kSides);
    for (int i = 0; i < kSides; ++i) {
        const double turn = 2 * std::numbers::pi * i / kSides;
        // Every other piece is a hair narrower, for their ends lie in each other.
        tipped(block, 0, diameter / 2 - middle * std::cos(turn), z - middle * std::sin(turn), width - 0.012 * (i % 2), thickness, side, turn * 180 / std::numbers::pi);
    }
    return tipped(hub, 0, diameter / 2, z, width + 0.04, 0.09, 0.09, 0);
}

Shape& Shape::tube(std::string_view block, double x, double y, double z, double diameter, double length) {
    const double narrow = diameter * kNarrow;
    leaning(block, x, y, z, diameter, narrow, length, 0).leaning(block, x, y, z, narrow, diameter, length - kStep, 0);
    return diameter > kLarge ? leaning(block, x, y, z, diameter * kFill, diameter * kFill, length - 2 * kStep, 0) : *this;
}

Shape& Shape::post(std::string_view block, double x, double z, double diameter, double y0, double y1) {
    const double narrow = diameter * kNarrow;
    facing(block, x, (y0 + y1) / 2, z, diameter, y1 - y0, narrow, 0);
    return facing(block, x, (y0 + y1) / 2, z, narrow, y1 - y0 - 0.02, diameter, 0);
}

namespace {

struct Face {
    std::array<double, 3> normal, origin;
};
using Triple = std::array<double, 3>;
double dot(const Triple& a, const Triple& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

struct Turned {
    Triple corner;
    std::array<Triple, 3> edge;
    Triple size;

    explicit Turned(const ModelPart& p) : corner{p.x, p.y, p.z}, size{p.width, p.height, p.length} {
        const double x = p.qx, y = p.qy, z = p.qz, w = p.qw;
        edge = {Triple{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)}, Triple{2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)},
                Triple{2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}};
    }
    Face face(std::size_t n) const {
        const std::size_t axis = n / 2;
        const double sign = n % 2 == 0 ? -1 : 1, far = n % 2 == 0 ? 0 : size[axis];
        Face f;
        for (std::size_t i = 0; i < 3; ++i) {
            f.normal[i] = sign * edge[axis][i];
            f.origin[i] = corner[i] + edge[axis][i] * far;
        }
        return f;
    }
    std::pair<double, double> reach(const Triple& along) const {
        double low = dot(corner, along), high = low;
        for (std::size_t k = 0; k < 3; ++k) {
            const double d = dot(edge[k], along) * size[k];
            (d < 0 ? low : high) += d;
        }
        return {low, high};
    }
};

// Two faces in one plane flicker in the game. The later part is meant to lie on top, so it grows by a hair there.
void lift_off(ModelPart& part, std::span<const ModelPart> others) {
    constexpr double kHair = 0.006;
    constexpr int kRounds = 4;
    for (int round = 0; round < kRounds; ++round) {
        bool grew = false;
        for (const ModelPart& under : others) {
            if (under.block == part.block) {
                continue;
            }
            const Turned below(under);
            for (std::size_t n = 0; n < 6; ++n) {
                const Turned mine(part);
                const Face face = mine.face(n);
                for (std::size_t m = 0; m < 6; ++m) {
                    const Face other = below.face(m);
                    const double above = dot(face.origin, face.normal) - dot(other.origin, face.normal);
                    if (dot(face.normal, other.normal) < 0.99999 || std::abs(above) > kHair - 0.0005) {
                        continue;
                    }
                    bool meet = true;
                    for (std::size_t k = 0; k < 3; ++k) {
                        const auto [low, high] = below.reach(mine.edge[k]);
                        const double from = dot(mine.corner, mine.edge[k]);
                        meet = meet && (k == n / 2 || (low < from + mine.size[k] && high > from));
                    }
                    if (!meet) {
                        continue;
                    }
                    const double by = kHair - above;
                    float& length = n / 2 == 0 ? part.width : n / 2 == 1 ? part.height : part.length;
                    length += f(by);
                    if (n % 2 == 0) {
                        part.x += f(face.normal[0] * by);
                        part.y += f(face.normal[1] * by);
                        part.z += f(face.normal[2] * by);
                    }
                    grew = true;
                    break;
                }
            }
        }
        if (!grew) {
            break;
        }
    }
}

}  // namespace

std::uint16_t Depot::add(Model model) {
    for (std::size_t i = 1; i < model.parts.size(); ++i) {
        lift_off(model.parts[i], std::span(model.parts).first(i));
    }
    const auto known = std::ranges::find_if(fleet_.models, [&](const Model& m) { return std::ranges::equal(m.parts, model.parts, same); });
    if (known != fleet_.models.end()) {
        return static_cast<std::uint16_t>(known - fleet_.models.begin());
    }
    fleet_.models.push_back(std::move(model));
    return static_cast<std::uint16_t>(fleet_.models.size() - 1);
}

void Depot::lift_what_is_laid_over() {
    const auto lift = [&](std::uint16_t over, std::uint16_t base) {
        if (over != kNoModel) {
            for (ModelPart& part : fleet_.models[over].parts) {
                lift_off(part, fleet_.models[base].parts);
            }
        }
    };
    // Kinds share these models, and what is lifted for one may meet a plane of another.
    for (int round = 0; round < 3; ++round) {
        for (const VehicleKind& kind : fleet_.kinds) {
            for (const std::uint16_t show : kind.shows.models) {
                std::ranges::for_each(kind.looks, [&](std::uint16_t look) { lift(show, look); });
            }
            for (const std::uint16_t show : kind.trailer_shows.models) {
                std::ranges::for_each(kind.trailer_looks, [&](std::uint16_t look) { lift(show, look); });
            }
            for (std::size_t i = 0; i < kind.open_doors.size(); ++i) {
                lift(kind.open_doors[i], kind.looks[i]);
            }
        }
    }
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
constexpr double kOver = 0.009;    // and how far it reaches over its edges

void both(Shape& s, std::string_view block, const LampPlan& p, bool front, double y0, double y1) {
    if (front) {
        s.pair(block, p.x0 - kOver, p.x1 + kOver, y0 - kOver, y1 + kOver, p.front - kDeep, p.front + kProud);
    } else {
        s.pair(block, p.back_x0 - kOver, p.back_x1 + kOver, y0 - kOver, y1 + kOver, p.back - kProud, p.back + kDeep);
    }
}

}  // namespace

void Depot::rear_lamps(Shows& shows, const LampPlan& p) {
    using namespace vehicle_blocks;
    const double low = p.back_y0, high = p.back_y1, third = (high - low) / 3;
    Shape night("rear lamps"), brake("brake lamps");
    both(night, kTail, p, false, low, low + third);
    brake.pair(kShiningTail, p.back_x0 - 0.018, p.back_x1 + 0.018, low - 0.018, high + 0.018, p.back - kProud - 0.015, p.back + kDeep);
    if (shows[Show::night_lights] == kNoModel) {
        shows[Show::night_lights] = add(shining(night));
    }
    shows[Show::brake_lights] = add(shining(brake));
    for (const bool left : {true, false}) {
        Shape s(left ? "left rear signal" : "right rear signal");
        const double middle = (p.back_x0 + p.back_x1) / 2, x0 = left ? middle : -p.back_x1, x1 = left ? p.back_x1 : -middle;
        s.box(kShiningAmber, left ? std::max(0.0, x0 - 0.027) : x0 - 0.027, left ? x1 + 0.027 : std::min(0.0, x1 + 0.027), low - 0.027, high + 0.027, p.back - kProud - 0.03, p.back + kDeep);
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
        s.box(kShiningAmber, left ? std::max(0.0, x0 - 0.018) : x0 - 0.018, left ? x0 + wide + 0.018 : std::min(0.0, x0 + wide + 0.018), p.y0 - 0.018, p.y1 + 0.018, p.front - kDeep, p.front + kProud + 0.015);
        const double middle = (p.back_x0 + p.back_x1) / 2;
        s.box(kShiningAmber, (left ? middle : -p.back_x1) - 0.027, (left ? p.back_x1 : -middle) + 0.027, p.back_y0 - 0.027, p.back_y1 + 0.027, p.back - kProud - 0.03, p.back + kDeep);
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
