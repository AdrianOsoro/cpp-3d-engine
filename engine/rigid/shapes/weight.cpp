#include "engine/rigid/shapes/weight.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <stdexcept>
#include <string>

#include "engine/base/trig.hpp"
#include "engine/rigid/shapes/hull.hpp"

namespace engine::rigid {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

using Rows = InertiaTable;

// Turns that make a symmetric table diagonal, one pair of axes after another (Jacobi's method). Four rounds leave nothing that a float could hold.
Quat axes_of(Rows& m) {
    Quat all;
    for (int round = 0; round < 6; ++round) {
        for (const auto& [p, q] : {std::array<std::size_t, 2>{0, 1}, {1, 2}, {2, 0}}) {
            if (std::abs(m[p][q]) <= 1e-12 * (std::abs(m[p][p]) + std::abs(m[q][q]))) {
                continue;
            }
            // The smaller one of the two turns that do it, at most an eighth of a round. With the other one the three axes can change places for ever: of 5000
            // tables 26 came out wrong, by up to 5 %.
            const double apart = m[p][p] - m[q][q], angle = 0.5 * trig::atan2(apart < 0 ? -2 * m[p][q] : 2 * m[p][q], std::abs(apart)), c = trig::cos(angle), s = trig::sin(angle);
            const Rows was = m;
            // m = R^T m R, of which only the two rows and columns p and q change.
            const std::size_t k = 3 - p - q;
            m[p][p] = c * c * was[p][p] + 2 * c * s * was[p][q] + s * s * was[q][q];
            m[q][q] = s * s * was[p][p] - 2 * c * s * was[p][q] + c * c * was[q][q];
            m[p][q] = m[q][p] = 0;
            m[p][k] = m[k][p] = c * was[p][k] + s * was[q][k];
            m[q][k] = m[k][q] = c * was[q][k] - s * was[p][k];
            const float half = static_cast<float>(angle / 2), sine = trig::sin(half);  // p, q and the third stand like x, y and z
            all = all * Quat{k == 0 ? sine : 0, k == 1 ? sine : 0, k == 2 ? sine : 0, trig::cos(half)};
        }
    }
    return evened(all);
}

}  // namespace

Weight weight_of(const Solid& solid, float density) {
    const Vec3 h = solid.half;
    if (solid.shape == Shape::ball) {
        const float mass = density * 4 / 3 * kPi * h.x * h.x * h.x;
        const float heavy = 0.4f * mass * h.x * h.x;
        return {mass, {heavy, heavy, heavy}};
    }
    if (solid.shape == Shape::capsule) {  // a cylinder, and a ball that is cut in half for its ends
        const float rr = h.x * h.x, middle = density * 2 * kPi * rr * h.y, ends = density * 4 / 3 * kPi * rr * h.x, mass = middle + ends;
        const float tumble = middle * (rr / 4 + h.y * h.y / 3) + ends * (0.4f * rr + h.y * h.y + 0.75f * h.x * h.y), roll = middle * rr / 2 + ends * 0.4f * rr;
        return {mass, {tumble, roll, tumble}};
    }
    if (solid.shape == Shape::hull) {
        return solid.hull->weight(density);
    }
    const float mass = density * 8 * h.x * h.y * h.z;
    return {mass, Vec3{h.y * h.y + h.z * h.z, h.x * h.x + h.z * h.z, h.x * h.x + h.y * h.y} * (mass / 3)};
}

Together together(std::span<const Heavy> parts) {
    double mass = 0, x = 0, y = 0, z = 0;
    for (const Heavy& p : parts) {
        const double m = static_cast<double>(p.weight.mass);
        mass += m, x += m * static_cast<double>(p.at.at.x), y += m * static_cast<double>(p.at.at.y), z += m * static_cast<double>(p.at.at.z);
    }
    if (!(mass > 0)) {
        throw std::invalid_argument("what holds together must weigh something");
    }
    const Vec3 middle{static_cast<float>(x / mass), static_cast<float>(y / mass), static_cast<float>(z / mass)};
    Rows all{};
    for (const Heavy& p : parts) {
        const Mat3 r = matrix(p.at.turn), own = r * scaling(p.weight.heavy) * flipped(r);
        const Vec3 d = p.at.at - middle;
        const std::array<double, 3> away{static_cast<double>(d.x), static_cast<double>(d.y), static_cast<double>(d.z)};
        const double m = static_cast<double>(p.weight.mass), far = away[0] * away[0] + away[1] * away[1] + away[2] * away[2];
        for (std::size_t i = 0; i < 3; ++i) {
            const std::array<float, 3> row{own.row[i].x, own.row[i].y, own.row[i].z};
            for (std::size_t k = 0; k < 3; ++k) {
                all[i][k] += static_cast<double>(row[k]) + m * ((i == k ? far : 0) - away[i] * away[k]);
            }
        }
    }
    return along_own_axes(mass, middle, all);
}

Together along_own_axes(double mass, Vec3 middle, InertiaTable inertia) {
    const Quat turn = axes_of(inertia);
    return {{static_cast<float>(mass), {static_cast<float>(inertia[0][0]), static_cast<float>(inertia[1][1]), static_cast<float>(inertia[2][2])}}, {middle, turn}};
}

Heavy checked(const OwnWeight& own) {
    constexpr double kRounding = 1e-5;  // of the largest inertia
    const auto refuse = [](const std::string& why) { throw std::invalid_argument("no body can weigh that: " + why); };
    if (!(own.mass > 0) || !std::isfinite(1 / own.mass) || !std::isfinite(own.mass)) {
        refuse(std::format("its mass is {} kg", own.mass));
    }
    if (!std::isfinite(own.middle.x) || !std::isfinite(own.middle.y) || !std::isfinite(own.middle.z)) {
        refuse(std::format("its middle is at {} {} {}", own.middle.x, own.middle.y, own.middle.z));
    }
    InertiaTable table{};
    double most = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        const Vec3 row = own.inertia.row[i];
        table[i] = {static_cast<double>(row.x), static_cast<double>(row.y), static_cast<double>(row.z)};
        for (const double number : table[i]) {
            if (!std::isfinite(number)) {
                refuse(std::format("row {} of its inertia is {} {} {}", i, row.x, row.y, row.z));
            }
            most = std::max(most, std::abs(number));
        }
    }
    for (const auto& [i, k] : {std::array<std::size_t, 2>{0, 1}, {1, 2}, {2, 0}}) {
        if (std::abs(table[i][k] - table[k][i]) > kRounding * most) {
            refuse(std::format("its inertia has {} in row {}, column {}, but {} in row {}, column {}", table[i][k], i, k, table[k][i], k, i));
        }
        table[i][k] = table[k][i] = (table[i][k] + table[k][i]) / 2;
    }
    const Together all = along_own_axes(static_cast<double>(own.mass), own.middle, table);
    const Vec3 main = all.weight.heavy;
    const float largest = std::max({main.x, main.y, main.z});
    for (const float one : {main.x, main.y, main.z}) {
        if (!(one > 0) || !std::isfinite(one) || !std::isfinite(1 / one)) {
            refuse(std::format("its inertia about one of its own axes is {} kg m2", one));
        }
    }
    const double others = static_cast<double>(main.x) + static_cast<double>(main.y) + static_cast<double>(main.z) - static_cast<double>(largest);
    if (static_cast<double>(largest) > others + kRounding * static_cast<double>(largest)) {
        refuse(std::format("about its own axes its inertia is {}, {} and {} kg m2, and one of them is more than the two others together", main.x, main.y, main.z));
    }
    return {all.weight, all.at};
}

}  // namespace engine::rigid
