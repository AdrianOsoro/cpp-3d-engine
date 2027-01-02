// How hair throws light back: held against a million rays through a cylinder of glass of our own, against what even light from all sides has to give, with eye and
// light exchanged, and against the same sums as the card does them. With the word "fit" it works out the curves in hair_light.cpp anew.
#include "engine/view/hair_light.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <print>
#include <string_view>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

namespace card {  // the file of the card, read as C++
#include "engine/tests/glsl.hpp"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wfloat-conversion"
#include "engine/card/shaders/hair_light.glsl"
#pragma GCC diagnostic pop
}  // namespace card

using namespace engine;

namespace {

constexpr double kPi = std::numbers::pi, kBends = 1.55;
double d(float v) { return static_cast<double>(v); }
double radians(double degrees) { return degrees * kPi / 180; }

// `up` from the plane that stands square to the hair, towards its tip, which looks along y; `round` about it.
Vec3 towards(double up, double round) { return {static_cast<float>(std::cos(up) * std::cos(round)), static_cast<float>(std::sin(up)), static_cast<float>(std::cos(up) * std::sin(round))}; }
constexpr Vec3 kAlong{0, 1, 0};
constexpr Hair kWhite{.red = 1, .green = 1, .blue = 1};

// Of light that is not polarised, how much a smooth surface of glass mirrors (Fresnel). `cosine`: outside.
double exactly_mirrored(double cosine) {
    const double in = std::sqrt(1 - (1 - cosine * cosine) / (kBends * kBends)), across = (cosine - kBends * in) / (cosine + kBends * in), along = (kBends * cosine - in) / (kBends * cosine + in);
    return (across * across + along * along) / 2;
}
double nearly_mirrored(double cosine) {  // as the lobes have it
    const double straight = (kBends - 1) * (kBends - 1) / ((kBends + 1) * (kBends + 1));
    return straight + (1 - straight) * std::pow(1 - cosine, 5);
}

// What comes out of a smooth cylinder, by way of its cross-section, all of it that is not lost: for the fits.
struct Section {
    double mirrored = 0, through = 0, wide = 0;
};
Section section(double half) {
    constexpr int kSteps = 20'000;
    const double bends = std::sqrt((kBends * kBends - 1) / (half * half) + 1);
    Section out;
    double weight = 0;
    for (int i = 0; i < kSteps; ++i) {
        const double off = (i + 0.5) / kSteps, outside = std::asin(off), inside = std::asin(off / bends), m = nearly_mirrored(half * std::cos(outside));
        out.mirrored += m / kSteps, out.through += (1 - m) * (1 - m) / kSteps;
        out.wide += (1 - m) * (1 - m) * m * 2 * (1 - std::cos(4 * inside - 2 * outside)), weight += (1 - m) * (1 - m) * m;
    }
    out.wide /= weight;
    return out;
}
std::array<double, 5> fitted(const std::vector<double>& x, const std::vector<double>& y) {  // least squares
    std::array<std::array<double, 6>, 5> m{};
    for (std::size_t i = 0; i < x.size(); ++i) {
        for (std::size_t r = 0; r < 5; ++r) {
            for (std::size_t c = 0; c < 5; ++c) {
                m[r][c] += std::pow(x[i], static_cast<double>(r + c));
            }
            m[r][5] += std::pow(x[i], static_cast<double>(r)) * y[i];
        }
    }
    for (std::size_t p = 0; p < 5; ++p) {
        for (std::size_t r = 0; r < 5; ++r) {
            const double by = r == p ? 0 : m[r][p] / m[p][p];
            for (std::size_t c = 0; c < 6; ++c) {
                m[r][c] -= by * m[p][c];
            }
        }
    }
    std::array<double, 5> out{};
    for (std::size_t p = 0; p < 5; ++p) {
        out[p] = m[p][5] / m[p][p];
    }
    return out;
}
void fit() {
    std::vector<double> x, mirrored, through, wide;
    for (int i = 0; i <= 90; ++i) {
        x.push_back(0.1 + i * 0.01);
        const Section s = section(x.back());
        mirrored.push_back(s.mirrored), through.push_back(s.through), wide.push_back(s.wide);
    }
    const auto say = [&](const char* name, const std::vector<double>& y) {
        const auto f = fitted(x, y);
        double worst = 0;
        for (std::size_t i = 0; i < x.size(); ++i) {
            worst = std::max(worst, std::abs(f[0] + x[i] * (f[1] + x[i] * (f[2] + x[i] * (f[3] + x[i] * f[4]))) - y[i]));
        }
        std::println("{}{{{:.4f}F, {:.4f}F, {:.4f}F, {:.4f}F, {:.4f}F}};  // off by {:.4f} at most", name, f[0], f[1], f[2], f[3], f[4], worst);
    };
    say("kMirrored", mirrored), say("kThrough", through), say("kWide", wide);
}

// RAYS. A cylinder of glass along y with radius 1 whose scales lean by `tilt`: its surface is round, but it mirrors and bends as if it looked a little to the root.
struct Ray3 {
    double x, y, z;
};
double dot3(Ray3 a, Ray3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
struct Came {  // of one of the three ways
    double light = 0, turned = 0;   // how much, and the same times 2 (1 - cosine round the hair); for what is returned only of light that was mirrored inside once
    double once = 0, middle = 0, sum = 0;  // of rays that meet the hair near its middle: how much, and times the sum of both angles
    std::array<double, 72> round{};         // by 5 degrees round the hair
};
std::array<Came, 3> shoot(double up, double tilt, int rays) {
    std::array<Came, 3> out;
    Dice dice(99);
    const Ray3 in{-std::cos(up), -std::sin(up), 0};
    for (int i = 0; i < rays; ++i) {
        const double off = (i + (dice.next(1000) + 0.5) / 1000) / rays * 2 - 1;
        double x = std::sqrt(1 - off * off), z = off, light = 1;
        Ray3 way = in;
        const auto leaving = [&](const Ray3& w, double much, std::size_t lobe, std::size_t met) {
            Came& c = out[lobe];
            const double round = std::atan2(w.z, w.x);
            c.light += much / rays;
            if (met <= 2) {
                c.turned += much / rays * 2 * (1 - std::cos(round)), c.once += much / rays;
                c.middle += std::abs(off) < 0.1 ? much : 0, c.sum += std::abs(off) < 0.1 ? much * (std::asin(std::clamp(w.y, -1.0, 1.0)) + up) : 0;
            }
            c.round[static_cast<std::size_t>((round + kPi) / (2 * kPi) * 72) % 72] += much / rays;
        };
        for (std::size_t met = 0; met < 12; ++met) {  // the surface, from outside or from inside
            const double side = met == 0 ? 1 : -1;
            const Ray3 normal{x * std::cos(tilt) * side, -std::sin(tilt) * side, z * std::cos(tilt) * side};  // to where the light comes from
            const double cosine = -dot3(way, normal), bends = met == 0 ? 1 / kBends : kBends, rest = 1 - bends * bends * (1 - cosine * cosine);
            const Ray3 back{way.x + 2 * cosine * normal.x, way.y + 2 * cosine * normal.y, way.z + 2 * cosine * normal.z};
            double mirrored = 1;
            Ray3 on = back;
            if (rest > 0 && cosine > 0) {
                const double other = std::sqrt(rest), by = bends * cosine - other;
                on = {bends * way.x + by * normal.x, bends * way.y + by * normal.y, bends * way.z + by * normal.z};
                mirrored = exactly_mirrored(met == 0 ? cosine : other);
            }
            if (met == 0) {
                leaving(back, mirrored, 0, met);
                way = on, light = 1 - mirrored;
            } else {
                leaving(on, light * (1 - mirrored), met == 1 ? 1 : 2, met);
                way = back, light *= mirrored;
            }
            const double flat = way.x * way.x + way.z * way.z, far = -2 * (x * way.x + z * way.z) / flat;
            x += far * way.x, z += far * way.z;
            const double even = std::sqrt(x * x + z * z);
            x /= even, z /= even;
        }
    }
    return out;
}

// The same of our lobes: summed up over all directions of the light, which is as good as over those of the eye.
struct Summed {
    std::array<double, 3> light{};
    std::array<std::array<double, 72>, 3> round{};
    std::array<double, 3> turned{};
};
Summed sum_up(const Hair& hair, double eye) {
    Summed out;
    constexpr int kUp = 720, kRound = 216;
    const Vec3 to_eye = towards(eye, 0);
    for (int i = 0; i < kUp; ++i) {
        const double up = ((i + 0.5) / kUp - 0.5) * kPi, part = std::cos(up) * kPi / kUp * 2 * kPi / kRound / kPi;
        for (int k = 0; k < kRound; ++k) {
            const double round = (k + 0.5) / kRound * 2 * kPi - kPi;
            const HairLobes l = hair_lobes(hair, kAlong, to_eye, towards(up, round));
            const std::array<double, 3> now{d(l.mirrored.x) * part, d(l.through.x) * part, d(l.returned.x) * part};
            for (std::size_t p = 0; p < 3; ++p) {
                out.light[p] += now[p], out.round[p][static_cast<std::size_t>(k * 72 / kRound)] += now[p], out.turned[p] += now[p] * 2 * (1 - std::cos(round));
            }
        }
    }
    return out;
}

void test_against_rays() {
    const int rays = kWatched ? 100'000 : 1'000'000;
    Hair smooth = kWhite;
    smooth.rough = 0.03F, smooth.tilt = 0;
    double worst = 0, worst_round = 0;
    for (const double up : {0.0, 30.0, 60.0}) {
        const std::array<Came, 3> glass = shoot(radians(up), 0, rays);
        const Summed ours = sum_up(smooth, radians(up));
        double apart = 0;
        for (std::size_t k = 0; k < 72; ++k) {
            apart += std::abs(glass[1].round[k] - ours.round[1][k]);
        }
        for (std::size_t p = 0; p < 3; ++p) {
            worst = std::max(worst, std::abs(glass[p].light - ours.light[p]));
        }
        worst_round = std::max(worst_round, apart / glass[1].light);
        const auto wide = [](double turned, double light) { return std::sqrt(turned / light) * 180 / kPi; };
        std::println("light at {:.0f} degrees: glass mirrors {:.3f}, lets through {:.3f}, returns {:.3f}; ours {:.3f}, {:.3f}, {:.3f}. Round the hair {:.1f} % of what goes through goes elsewhere; the returned is {:.0f} degrees wide, ours {:.0f}", up,
                     glass[0].light, glass[1].light, glass[2].light, ours.light[0], ours.light[1], ours.light[2], 100 * apart / glass[1].light, wide(glass[2].turned, glass[2].once), wide(ours.turned[2], ours.light[2]));
    }
    std::println("off by {:.3f} of all light at most (limit 0.04), round the hair by {:.1f} % (limit 8)", worst, 100 * worst_round);
    CHECK(worst < 0.04 && worst_round < 0.08);

    // Scales that lean: by how much each way of light turns with them, for light that meets the middle of the hair.
    const double tilt = 0.05;
    const std::array<double, 3> asked{-2 * tilt, 2 * (kBends - 1) * tilt, (4 * kBends - 2) * tilt};
    for (const double up : {0.0, 30.0, -30.0, 60.0}) {
        const std::array<Came, 3> glass = shoot(radians(up), tilt, rays);
        std::print("scales that lean by {:.1f} degrees, light at {:.0f}:", tilt * 180 / kPi, up);
        for (std::size_t p = 0; p < 3; ++p) {
            const double leans = glass[p].sum / glass[p].middle;
            std::print(" {:.2f} (ours {:.2f})", leans * 180 / kPi, asked[p] * 180 / kPi);
            CHECK(up != 0 || std::abs(leans - asked[p]) < radians(1));
        }
        std::println("");
    }
}

// A wide lobe leans towards where more light is thrown back at all: that is not its own angle, so sleek hair is asked. What it comes to in usual hair is only said.
void test_peaks() {
    for (const float rough : {0.05F, 0.12F}) {
        const Hair hair{.rough = rough};
        const double tilt = d(hair.tilt);
        const std::array<double, 3> asked{-2 * tilt, 2 * (kBends - 1) * tilt, (4 * kBends - 2) * tilt};
        for (const int most : {30, 60}) {
            std::array<double, 3> worst{};
            for (int eye = -most; eye <= most; eye += 10) {
                for (std::size_t p = 0; p < 3; ++p) {
                    double best = -1, at = 0;
                    for (int i = -4450; i <= 4450; ++i) {
                        const double up = i * 0.02;
                        const HairLobes l = hair_lobes(hair, kAlong, towards(radians(eye), 0), towards(radians(up), p == 1 ? kPi : 0));
                        const float now = p == 0 ? l.mirrored.x : p == 1 ? l.through.x : l.returned.x;
                        if (d(now) > best) {
                            best = d(now), at = up;
                        }
                    }
                    worst[p] = std::max(worst[p], std::abs(at + eye - asked[p] * 180 / kPi));
                }
            }
            std::println("rough {}, eyes up to {} degrees: the lobes are brightest {:.2f}, {:.2f} and {:.2f} degrees from where they should be at most{}", rough, most, worst[0], worst[1], worst[2], rough < 0.1F ? " (limit 1)" : "");
            CHECK(rough > 0.1F || std::ranges::max(worst) < 1);
        }
    }
}

void test_even_light() {
    for (const Hair& hair : {Hair{.red = 1, .green = 1, .blue = 1, .rough = 0.12F, .tilt = 0}, kWhite, Hair{.red = 1, .green = 1, .blue = 1, .rough = 0.08F}, Hair{.red = 1, .green = 1, .blue = 1, .rough = 0.3F}, Hair{.red = 1, .green = 1, .blue = 1, .tilt = 0.1F}}) {
        double least = 2, least_all = 2, most = 0, mean = 0, weight = 0;
        for (int up = -88; up <= 88; up += 4) {
            const Summed s = sum_up(hair, radians(up));
            const double all = s.light[0] + s.light[1] + s.light[2], counts = std::cos(radians(up)) * std::cos(radians(up));
            least = std::abs(up) <= 60 ? std::min(least, all) : least, least_all = std::min(least_all, all), most = std::max(most, all), mean += all * counts, weight += counts;
        }
        mean /= weight;
        std::println("white hair, rough {}, scales at {}: even light gives back {:.3f} in the mean (limit 0.9 to 1), at least {:.3f} up to 60 degrees and {:.3f} up to 88, at most {:.3f} (limit 1)", hair.rough, hair.tilt, mean, least, least_all, most);
        CHECK(mean >= 0.9 && most <= 1.005);
        CHECK(hair.rough > 0.2F || hair.tilt > 0.06F || least >= 0.9);
    }
    // Among others, however thick it stands and however much light comes straight to it.
    double least = 2, most = 0;
    for (const float thick : {0.0F, 0.5F, 1.0F}) {
        for (const float reached : {0.0F, 0.3F, 1.0F}) {
            for (const double eye : {0.0, 30.0, -50.0}) {
                double sum = 0;
                constexpr int kUp = 720, kRound = 180;
                for (int i = 0; i < kUp; ++i) {
                    const double up = ((i + 0.5) / kUp - 0.5) * kPi, part = std::cos(up) * kPi / kUp * 2 * kPi / kRound / kPi;
                    for (int k = 0; k < kRound; ++k) {
                        sum += d(back_from_hair(kWhite, {{1, 0, 0}, thick, reached}, kAlong, towards(radians(eye), 0.5), towards(up, (k + 0.5) / kRound * 2 * kPi)).x) * part;
                    }
                }
                most = std::max(most, sum), least = thick == 1 || (thick == 0 && reached == 1) ? std::min(least, sum) : least;
            }
        }
    }
    std::println("the same among other hairs: {:.3f} to {:.3f} (limit 0.9 to 1)", least, most);
    CHECK(least >= 0.9 && most <= 1.005);
}

void test_exchange_and_card() {
    Dice dice(4);
    const auto any = [&] { return static_cast<float>(dice.next(20'001)) / 10'000 - 1; };
    const auto direction = [&] {
        for (;;) {
            const Vec3 v{any(), any(), any()};
            if (dot(v, v) < 1 && dot(v, v) > 0.01F) {
                return unit(v);
            }
        }
    };
    double worst = 0, worst_card = 0;
    for (int i = 0; i < 20'000; ++i) {
        const Hair hair{.red = (any() + 1) / 2, .green = (any() + 1) / 2, .blue = (any() + 1) / 2, .rough = 0.05F + (any() + 1) / 8, .tilt = (any() + 1) / 20};
        const Vec3 along = direction(), eye = direction(), light = direction(), outward = direction();
        const auto cosine = [&](Vec3 v) { return std::sqrt(std::max(1 - d(dot(along, v)) * d(dot(along, v)), 0.0)); };
        const HairLobes there = hair_lobes(hair, along, eye, light), back = hair_lobes(hair, along, light, eye);
        const auto compare = [&](Vec3 a, Vec3 b) {  // without how slantwise the light meets the hair
            const double first = d(a.y) / cosine(light), second = d(b.y) / cosine(eye);
            worst = std::max(worst, std::abs(first - second) / (first + second + 0.01));
        };
        if (cosine(eye) > 0.05 && cosine(light) > 0.05) {
            compare(there.mirrored, back.mirrored), compare(there.through, back.through), compare(there.returned, back.returned);
        }
        const float thick = (any() + 1) / 2, reached = (any() + 1) / 2;
        const Vec3 here = back_from_hair(hair, {outward, thick, reached}, along, eye, light);
        const auto v = [](Vec3 a) { return card::vec3(a.x, a.y, a.z); };
        const card::vec3 drawn = card::back_from_hair(card::vec3(hair.red, hair.green, hair.blue), hair.rough, hair.tilt, v(along), v(eye), v(light), v(outward), thick, reached);
        for (const auto& [a, b] : {std::pair{here.x, drawn.x}, std::pair{here.y, drawn.y}, std::pair{here.z, drawn.z}}) {
            CHECK(std::isfinite(a) && a >= 0);
            worst_card = std::max(worst_card, d(std::abs(a - b)) / (d(a) + 0.01));
        }
    }
    std::println("with eye and light exchanged it differs by {:.1e} (limit 1e-3); the card's file, read as C++, by {:.1e} (limit 1e-3)", worst, worst_card);
    CHECK(worst < 1e-3 && worst_card < 1e-3);
}

// What one expects of hair: dark hair gleams white and brown, and light behind it shines through.
void test_looks() {
    const Hair brown{};
    const HairLobes behind = hair_lobes(brown, kAlong, towards(0, 0), towards(0.055, kPi)), before = hair_lobes(brown, kAlong, towards(0, 0), towards(-0.1, 0)), tip = hair_lobes(brown, kAlong, towards(0, 0), towards(0.21, 0));
    CHECK(behind.through.x > 5 * before.mirrored.x && before.mirrored.x > before.returned.x && tip.returned.x > tip.mirrored.x);
    CHECK(behind.through.x > 1.3F * behind.through.z && tip.returned.x > 2 * tip.returned.z);
    const AmongHair shaded{.outward = {1, 0, 0}, .thick = 1, .reached = 0};
    CHECK(back_from_hair(brown, shaded, kAlong, towards(0, 0), towards(0, 0)).x > 0 && back_from_hair(brown, shaded, kAlong, towards(0, 0), towards(0, kPi)).x < 1e-6F);
}

}  // namespace

int main(int count, char** words) {
    if (count > 1 && std::string_view(words[1]) == "fit") {
        fit();
        return 0;
    }
    test_against_rays();
    test_peaks();
    test_even_light();
    test_exchange_and_card();
    test_looks();
}
