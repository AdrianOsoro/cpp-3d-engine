#include "life/carver.hpp"

#include <cmath>
#include <numbers>

namespace carving {

namespace {

double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 unit(V3 v) { return v * (1 / std::sqrt(dot(v, v))); }
V3 between(V3 a, V3 b, double share) { return a + (b - a) * share; }
V3 about_y(V3 v, double degrees) {
    const double a = degrees * std::numbers::pi / 180, c = std::cos(a), s = std::sin(a);
    return {v.x * c + v.z * s, v.y, v.z * c - v.x * s};
}

// A block of this size round `middle`, whose own axes lie along x, y and z.
ModelPart part_of(std::string_view block, V3 middle, V3 size, V3 x, V3 y, V3 z) {
    // The turn that takes the axes there, from the matrix with these columns; the largest term first keeps it exact.
    double qx, qy, qz, qw;
    if (const double sum = x.x + y.y + z.z; sum > 0) {
        const double s = 2 * std::sqrt(1 + sum);
        qw = s / 4, qx = (y.z - z.y) / s, qy = (z.x - x.z) / s, qz = (x.y - y.x) / s;
    } else if (x.x > y.y && x.x > z.z) {
        const double s = 2 * std::sqrt(1 + x.x - y.y - z.z);
        qw = (y.z - z.y) / s, qx = s / 4, qy = (y.x + x.y) / s, qz = (z.x + x.z) / s;
    } else if (y.y > z.z) {
        const double s = 2 * std::sqrt(1 + y.y - x.x - z.z);
        qw = (z.x - x.z) / s, qx = (y.x + x.y) / s, qy = s / 4, qz = (z.y + y.z) / s;
    } else {
        const double s = 2 * std::sqrt(1 + z.z - x.x - y.y);
        qw = (x.y - y.x) / s, qx = (z.x + x.z) / s, qy = (z.y + y.z) / s, qz = s / 4;
    }
    const V3 corner = middle - x * (size.x / 2) - y * (size.y / 2) - z * (size.z / 2);
    const auto f = [](double v) { return static_cast<float>(v); };
    return {std::string(block), f(corner.x), f(corner.y), f(corner.z), f(size.x), f(size.y), f(size.z), f(qx), f(qy), f(qz), f(qw)};
}

}  // namespace

V3 Carver::turned(V3 v) const { return about_y(v, turn_); }

void Carver::limb(std::string_view block, V3 a, V3 b, double width, double depth, V3 front) const {
    const V3 y = unit(turned(b - a));
    V3 toward = turned(front);
    if (std::abs(dot(y, unit(toward))) > 0.98) {
        toward = {0, 1, 0};
    }
    const V3 z = unit(toward - y * dot(y, toward)), x = cross(y, z);
    const V3 size = V3{width, std::sqrt(dot(b - a, b - a)), depth} * scale_;
    parts_.push_back(part_of(block, at_ + turned(between(a, b, 0.5)) * scale_, size, x, y, z));
}

void Carver::box(std::string_view block, V3 middle, V3 size, double turn) const {
    const V3 x = turned(about_y({1, 0, 0}, turn)), z = turned(about_y({0, 0, 1}, turn));
    parts_.push_back(part_of(block, at_ + turned(middle) * scale_, size * scale_, x, {0, 1, 0}, z));
}

void person(const Carver& c, const Joints& j, const Dress& d, const Metal& m) {
    for (std::size_t i = 0; i < 2; ++i) {
        const double side = i == 0 ? 1 : -1;
        // Legs: a little longer than from joint to joint, so that no gap opens at a bent knee.
        const V3 thigh = j.hip + V3{side * 0.095, 0, 0};
        const V3 calf = unit(j.ankle[i] - j.knee[i]);
        c.limb(m.plain, thigh, j.knee[i] - calf * 0.02, 0.165, 0.18);
        c.limb(d.boots ? m.dark : m.plain, j.knee[i] - calf * 0.07, j.ankle[i], 0.125, 0.14);
        const V3 toe = about_y({0, 0, 1}, j.toes[i]);
        c.box(m.dark, j.ankle[i] + toe * 0.06 + V3{0, -0.045, 0}, {0.105, 0.09, 0.27}, j.toes[i]);
        // Arms.
        const V3 fore = unit(j.hand[i] - j.elbow[i]);
        c.limb(m.plain, j.shoulder[i] + V3{0, 0.03, 0}, j.elbow[i] + unit(j.elbow[i] - j.shoulder[i]) * 0.03, 0.12, 0.13);
        c.limb(d.rolled_sleeves ? m.light : m.plain, j.elbow[i] - fore * 0.04, j.hand[i], 0.095, 0.10);
        c.limb(m.dark, j.hand[i] - fore * 0.05, j.hand[i] - fore * 0.01, 0.112, 0.117);  // the cuff
        c.limb(m.light, j.hand[i], j.hand[i] + fore * 0.12, 0.085, 0.05);
        c.limb(m.plain, j.neck + V3{0, 0.02, 0}, j.shoulder[i] + V3{side * 0.03, 0.02, 0}, 0.15, 0.10);  // the slope of the shoulder
        if (d.epaulettes) {
            c.box(m.light, j.shoulder[i] + V3{side * 0.02, 0.095, 0}, {0.15, 0.035, 0.15});
        }
    }
    const V3 chest = between(j.waist, j.neck, 0.45);
    c.limb(m.plain, j.hip - (j.waist - j.hip) * 0.4, j.waist, 0.335, 0.22);
    c.limb(m.plain, j.waist - (chest - j.waist) * 0.1, chest, 0.33, 0.215);
    c.limb(m.plain, chest, j.neck, 0.39, 0.225);
    c.limb(m.plain, j.waist, between(chest, j.neck, 0.75), 0.25, 0.275);  // rounds the chest
    const V3 up = unit(j.neck - j.waist), ahead = unit(cross({1, 0, 0}, up));
    // The opening of the coat: two lapels and a lighter shirt between them.
    c.limb(m.light, chest + ahead * 0.137, j.neck + ahead * 0.115, 0.09, 0.02);
    for (const double side : {-1.0, 1.0}) {
        c.limb(m.dark, between(j.waist, chest, 0.4) + ahead * 0.143 + V3{side * 0.02, 0, 0}, j.neck + ahead * 0.122 + V3{side * 0.085, 0, 0}, 0.05, 0.025);
    }
    if (d.coat > 0) {
        constexpr int kPanels = 8;
        const double top = j.waist.y + 0.02;
        for (int n = 0; n < kPanels; ++n) {
            // It hangs open in front: the panels start and end beside the middle.
            const double a = (n + 0.5) / kPanels * 2 * std::numbers::pi;
            const V3 out{std::sin(a), 0, std::cos(a)};
            const double flare = 0.05 + 0.12 * (top - d.coat);
            const V3 from{j.waist.x + out.x * 0.165, top, j.waist.z + out.z * 0.12};
            const V3 to{j.waist.x + out.x * (0.165 + flare), d.coat, j.waist.z + out.z * (0.12 + flare)};
            c.limb(n % 2 == 0 ? m.plain : m.dark, from, to, 0.17, 0.035, out);
        }
    } else {
        c.limb(m.dark, j.waist - V3{0, 0.02, 0}, j.waist + V3{0, 0.03, 0}, 0.35, 0.29);  // the belt
    }
    // Neck and head. Three crossing blocks round the skull; hair, brow, nose and beard give it a face.
    c.limb(m.light, j.neck - V3{0, 0.02, 0}, between(j.neck, j.head, 0.6), 0.115, 0.12);
    c.limb(m.dark, j.neck + V3{0, 0.0, 0}, j.neck + V3{0, 0.045, 0}, 0.16, 0.165);  // the collar
    const auto on_head = [&](V3 v) { return j.head + about_y(v, j.looks); };
    const auto piece = [&](std::string_view block, V3 middle, V3 size) { c.box(block, on_head(middle), size, j.looks); };
    piece(m.light, {0, 0, 0.005}, {0.125, 0.225, 0.19});
    piece(m.light, {0, 0.015, -0.005}, {0.16, 0.15, 0.155});
    piece(m.dark, {0, 0.085, -0.015}, {0.168, 0.075, 0.185});
    piece(m.dark, {0, 0.115, -0.01}, {0.12, 0.05, 0.15});
    piece(m.dark, {0, 0.02, -0.075}, {0.165, 0.15, 0.06});
    piece(m.dark, {0, 0.027, 0.0965}, {0.11, 0.02, 0.012});  // the shade below the brow
    piece(m.light, {0, 0.0, 0.11}, {0.028, 0.055, 0.03});
    if (d.beard) {
        piece(m.dark, {0, -0.085, 0.07}, {0.13, 0.095, 0.09});
        piece(m.dark, {0, -0.14, 0.075}, {0.085, 0.06, 0.06});
        piece(m.dark, {0, -0.035, 0.104}, {0.08, 0.02, 0.02});
    } else {
        piece(m.dark, {0, -0.055, 0.1}, {0.05, 0.01, 0.008});
    }
}

}  // namespace carving
