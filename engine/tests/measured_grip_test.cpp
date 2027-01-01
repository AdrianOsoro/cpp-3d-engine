// How tyres hold, how fast a row of dominoes falls and how far a strip of cloth hangs over an edge, against what was measured.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <print>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/rigid/soft/soft_plans.hpp"
#include "engine/rigid/vehicles/tyre.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/measured.hpp"
#include "engine/tests/parts.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr double kG = 9.81;
double as_double(float v) { return static_cast<double>(v); }
float as_float(double v) { return static_cast<float>(v); }

// Car tyres that brake on dry tar, up to where they grip best: F / (mu Fz) = 3 x - 3 x^2 + x^3 with x = C slip / (3 mu), full from x = 1 on. Summer tyres: C 36 to 39
// of the load and mu 1.2; winter tyres 25 and 1.2. Svendenius, Lund 2007, from measurements of VTI: https://lup.lub.lu.se/search/files/4374572/8627410.pdf
bool brakes_like(std::string_view name, double stiff, double most) {
    bool good = true;
    const double full = 3 * most / stiff;
    for (const double part : {0.1, 0.25, 0.5, 0.75, 1.0}) {
        const double ours = as_double(tyre_holds(as_float(part * full)));
        good &= measured::row(std::format("{} tyre at {:.1f} % slip, of its most", name, part * full * 100), 3 * part - 3 * part * part + part * part * part, {ours, ours, ours}, 0.1);
    }
    return good;
}
void test_summer_tyre() { CHECK(brakes_like("summer", 37.5, 1.2)); }
void test_winter_tyre() { CHECK(brakes_like("winter", 25, 1.2)); }

// A van tyre with 4000 N on it, sliding: 0.735 at 23 % slip, 0.86 at 56 %, 0.82 at 94 %. Toropov et al.,
// https://aseestant.ceon.rs/index.php/jaes/article/download/41487/22491. Ours is asked with the most that was measured.
void test_van_tyre() {
    bool good = true;
    for (const auto& [slip, truth] : {std::pair{0.23, 0.735}, {0.56, 0.86}, {0.94, 0.82}}) {
        const double ours = 0.86 * as_double(tyre_holds(as_float(slip)));
        good &= measured::row(std::format("van tyre at {:.0f} % slip, friction", slip * 100), truth, {ours, ours, ours}, 0.1 * truth);
    }
    CHECK(good);
}

// How fast a row of dominoes falls, by sqrt(g H), once it has settled. All stones turn about their lower edge and do not slip on the table.
double domino_speed(double high, double gap, int rate) {
    World world;
    world.add({.solid = {.half = {as_float(80 * high), 0.5f, 3}}, .where = {{0, -0.5, 0}, {}}, .density = 0, .friction = 3.2f});  // with a stone that makes 0.8
    const double thick = 0.179 * high, from_one_to_next = gap * high + thick;
    constexpr int kFirst = 20, kLast = 40, kAll = 50;
    std::vector<BodyId> all;
    for (int i = 0; i < kAll; ++i) {
        all.push_back(world.add({.solid = {.half = {as_float(thick / 2), as_float(high / 2), as_float(high / 4)}}, .where = {{i * from_one_to_next, high / 2, 0}, {}}, .density = 1200, .friction = 0.2f}));
    }
    // A finger pushes the first one over.
    const double falls = 1.5 * std::sqrt(kG / high);
    world.push_and_turn(all[0], Vec3{as_float(falls * high / 2), 0, 0} * world.mass(all[0]), Vec3{0, 0, as_float(-falls * (high * high + thick * thick) / 12)} * world.mass(all[0]));
    std::array<double, 2> when{-1, -1};
    for (int i = 1; i < 20 * rate && when[1] < 0; ++i) {
        std::ranges::for_each(all, [&](BodyId id) { world.wake(id); });
        world.step(1 / static_cast<float>(rate));
        for (std::size_t k = 0; k < 2; ++k) {  // the next one is struck when it begins to lean
            const Vec3 up = turned(world.where(all[k == 0 ? kFirst : kLast]).turn, {0, 1, 0});
            when[k] = when[k] < 0 && up.x > 0.02f ? static_cast<double>(i) / rate : when[k];
        }
    }
    return when[1] < 0 ? 0 : (kLast - kFirst) * from_one_to_next / (when[1] - when[0]) / std::sqrt(kG * high);
}
bool dominoes(double high, std::span<const std::pair<double, double>> all, double permitted) {
    bool good = true;
    for (const auto& [gap, truth] : all) {
        good &= measured::row(std::format("dominoes of {:.0f} cm, {:.2f} of that apart, speed by sqrt(g H)", high * 100, gap), truth, measured::at_each_rate([&](int rate) { return domino_speed(high, gap, rate); }), permitted * truth);
    }
    return good;
}
// Exact for stones 0.179 of their height thick, with a friction of 0.2 and no bounce: van Leeuwen, https://arxiv.org/abs/physics/0401018, table 1.
constexpr std::pair<double, double> kExact[] = {{0.2, 1.43423}, {0.3, 1.37279}, {0.4, 1.32193}, {0.5, 1.27272}, {0.6, 1.22009}, {0.7, 1.15958}};
void test_dominoes() { CHECK(dominoes(1, kExact, 0.02)); }
void test_small_dominoes() { CHECK(dominoes(0.05, kExact, 0.02)); }
// Measured by their sound: Larham, https://arxiv.org/abs/0803.2898, table 1, without the three rows that he calls less reliable. He does not say how thick his
// stones were nor how smooth, so these are van Leeuwen's.
void test_dominoes_heard() {
    constexpr std::pair<double, double> kHeard[] = {{0.23, 1.53}, {0.33, 1.51}, {0.43, 1.47}, {0.53, 1.50}, {0.62, 1.40}, {0.72, 1.33}};
    CHECK(dominoes(0.05, kHeard, 0.15));
}

// A strip that sticks out level from a table. How far its end hangs down by how far it reaches depends only on G = weight of a square metre times length^3 by what
// it holds against bending: Romero et al. 2021, https://elan.inrialpes.fr/people/vromerog/pdf/romero2021b.pdf, whose curves were also measured on rods and ribbons.
void test_cantilever() {
    bool good = true;
    for (const auto& [load, truth] : {std::pair{0.1, 0.0125}, {1.0, 0.1246}, {10.0, 1.067}, {100.0, 5.888}}) {
        const auto hangs = [&](int rate) {
            constexpr int kCells = 40;
            const double weighs = 0.3, length = 1, cell = length / (kCells - 0.5);  // the table ends in the middle of the first cell, which is held
            SoftPlan plan = cloth({.wide = as_float(cell * kCells), .high = as_float(cell * 2), .across = kCells, .down = 2, .weighs = as_float(weighs), .stiff = 5000, .bends = as_float(weighs * kG * length * length * length / load)});
            SoftBody strip(plan, {{0, 5, 0}, turn_about({1, 0, 0}, -std::numbers::pi_v<float> / 2)});
            for (std::uint32_t row = 0; row <= 2; ++row) {
                strip.hold(row * (kCells + 1)), strip.hold(row * (kCells + 1) + 1);
            }
            World world;
            for (int i = 0; i < 10 * rate; ++i) {
                strip.wake();
                strip.act(world, 1 / static_cast<float>(rate));
                world.step(1 / static_cast<float>(rate));
            }
            const Vec3 end = strip.at(kCells + 1 + kCells) - strip.at(kCells + 1 + 1);
            return -as_double(end.y) / (as_double(end.x) + cell / 2);
        };
        good &= measured::row(std::format("strip over an edge, G = {}, hangs down by what it reaches", load), truth, measured::at_each_rate(hangs), 0.1 * truth);
    }
    CHECK(good);
}

constexpr Part kParts[] = {{"summer_tyre", test_summer_tyre}, {"winter_tyre", test_winter_tyre}, {"van_tyre", test_van_tyre}, {"dominoes", test_dominoes}, {"small_dominoes", test_small_dominoes}, {"dominoes_heard", test_dominoes_heard}, {"cantilever", test_cantilever}};

}  // namespace

int main(int argc, char** argv) { run_parts(kParts, argc, argv); }
