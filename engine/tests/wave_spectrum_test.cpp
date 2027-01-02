// The waves of open water: the transform against the plain sum of all waves, what it keeps, one wave in and one sine out, heights like those of the
// spectrum, crests as fast as their length says, squares that fit on to themselves, and always the same numbers. "bench" says how long it takes.
#include "engine/view/waves.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstring>
#include <numbers>
#include <print>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

constexpr double kPi = std::numbers::pi;
double d(float v) { return static_cast<double>(v); }

void test_transform() {
    constexpr std::size_t kCount = 32;
    const std::vector<float> turn = turns_for(kCount);
    Dice dice;
    SeaSums s;
    for (std::size_t i = 0; i < kCount * kCount; ++i) {
        s.re.push_back(static_cast<float>(dice.next(2001)) / 1000 - 1), s.im.push_back(static_cast<float>(dice.next(2001)) / 1000 - 1);
    }
    const SeaSums in = s;
    add_up_waves(s, kCount, turn);
    double worst = 0, before = 0, after = 0;
    for (std::size_t z = 0; z < kCount; ++z) {
        for (std::size_t x = 0; x < kCount; ++x) {
            double re = 0, im = 0;
            for (std::size_t m = 0; m < kCount; ++m) {
                for (std::size_t n = 0; n < kCount; ++n) {
                    const double angle = 2 * kPi * static_cast<double>((m * z + n * x) % kCount) / kCount, c = std::cos(angle), i = std::sin(angle);
                    const double r = d(in.re[m * kCount + n]), q = d(in.im[m * kCount + n]);
                    re += r * c - q * i, im += r * i + q * c;
                }
            }
            const std::size_t at = z * kCount + x;
            worst = std::max({worst, std::abs(re - d(s.re[at])), std::abs(im - d(s.im[at]))});
            before += d(in.re[at]) * d(in.re[at]) + d(in.im[at]) * d(in.im[at]), after += d(s.re[at]) * d(s.re[at]) + d(s.im[at]) * d(s.im[at]);
        }
    }
    const double usual = std::sqrt(after / (kCount * kCount)), kept = after / (kCount * kCount) / before - 1;
    std::println("the transform is off from the plain sum by {:.1e} of a usual number (limit 1e-5), the sum of squares by {:.1e} (limit 1e-5)", worst / usual, std::abs(kept));
    CHECK(worst / usual < 1e-5 && std::abs(kept) < 1e-5);

    // One wave in, one sine out: 3 times round along the row and -5 times across.
    constexpr std::size_t kWide = 256;
    const std::vector<float> wide = turns_for(kWide);
    SeaSums one{.re = std::vector<float>(kWide * kWide), .im = std::vector<float>(kWide * kWide), .other_re = {}, .other_im = {}};
    one.re[(kWide - 5) * kWide + 3] = 0.5F, one.re[5 * kWide + kWide - 3] = 0.5F;
    add_up_waves(one, kWide, wide);
    double off = 0;
    for (std::size_t z = 0; z < kWide; ++z) {
        for (std::size_t x = 0; x < kWide; ++x) {
            off = std::max({off, std::abs(d(one.re[z * kWide + x]) - std::cos(2 * kPi * (3 * static_cast<double>(x) - 5 * static_cast<double>(z)) / kWide)), std::abs(d(one.im[z * kWide + x]))});
        }
    }
    std::println("one wave of 1 m in, one sine out: off by {:.1e} m, and what is not real is part of that (limit 1e-5)", off);
    CHECK(off < 1e-5);
}

using Field = float SeaPoint::*;
constexpr std::array<Field, 8> kFields{&SeaPoint::aside_east, &SeaPoint::height, &SeaPoint::aside_south, &SeaPoint::pull_both, &SeaPoint::slope_east, &SeaPoint::slope_south, &SeaPoint::pull_east, &SeaPoint::pull_south};

std::vector<SeaPoint> points(const SeaSquare& square, double seconds) {
    std::vector<SeaPoint> out(square.count() * square.count());
    square.at(seconds, out);
    return out;
}

void test_squares(const Sea& sea) {
    for (const SeaSquare& square : sea.squares()) {
        const double time = 1234.5;
        const std::vector<SeaPoint> all = points(square, time);
        const std::vector<SeaPoint> again = points(square, time);
        CHECK(std::memcmp(all.data(), again.data(), all.size() * sizeof(SeaPoint)) == 0);
        const double cell = d(square.edge()) / static_cast<double>(square.count());
        double worst = 0, edges = 0;
        std::array<double, 8> usual{};
        for (const SeaPoint& p : all) {
            for (std::size_t f = 0; f < 8; ++f) {
                CHECK(std::isfinite(p.*kFields[f]));
                usual[f] += d(p.*kFields[f]) * d(p.*kFields[f]) / static_cast<double>(all.size());
            }
        }
        Dice dice(17);
        for (int i = 0; i < 40; ++i) {
            const std::size_t x = i % 4 == 0 ? 0 : dice.next(256), z = i % 5 == 0 ? 255 : dice.next(256);
            const double east = static_cast<double>(x) * cell, south = static_cast<double>(z) * cell;
            const SeaPoint sum = square.plain(time, east, south), beyond = square.plain(time, east + d(square.edge()), south - 2 * d(square.edge()));
            for (std::size_t f = 0; f < 8; ++f) {
                worst = std::max(worst, std::abs(d(all[z * 256 + x].*kFields[f]) - d(sum.*kFields[f])) / std::sqrt(usual[f]));
                edges = std::max(edges, std::abs(d(beyond.*kFields[f]) - d(sum.*kFields[f])) / std::sqrt(usual[f]));
            }
        }
        // From one point to the next it is as far over the edge as inside.
        double inside = 0, over = 0;
        for (std::size_t z = 0; z < 256; ++z) {
            for (std::size_t x = 0; x < 256; ++x) {
                const double step = d(all[z * 256 + (x + 1) % 256].height - all[z * 256 + x].height), down = d(all[(z + 1) % 256 * 256 + x].height - all[z * 256 + x].height);
                (x == 255 ? over : inside) += step * step / (x == 255 ? 256.0 : 256.0 * 255);
                (z == 255 ? over : inside) += down * down / (z == 255 ? 256.0 : 256.0 * 255);
            }
        }
        std::println("square of {} m: {} waves, usually {:.3f} m high; off from the plain sum by {:.1e} (limit 1e-4); one square farther the same to {:.1e} (1e-4); steps over the edge {:.2f} times those inside (0.8 to 1.25); mean square {:+.1e} from its waves' (3e-2: where two run against each other it beats)",
                     square.edge(), square.waves(), std::sqrt(usual[1]), worst, edges, std::sqrt(over / inside), usual[1] / square.spread() - 1);
        CHECK(worst < 1e-4 && edges < 1e-4 && over / inside > 0.64 && over / inside < 1.5625 && std::abs(usual[1] / square.spread() - 1) < 3e-2);
    }
}

// The heights against the spectrum itself, summed up finely over all lengths that the squares hold.
void test_heights() {
    for (const SeaSetup& setup : {SeaSetup{}, SeaSetup{.wind_east = -3, .wind_south = 4, .over = 3000, .depth = 4}, SeaSetup{.wind_east = 12, .wind_south = 5, .over = 50'000, .depth = 8}}) {
        const Sea sea(setup);
        double wanted = 0;
        const double least = 2 * kPi / 400 / 2, most = 2 * kPi / 9 * 127;
        constexpr int kSteps = 20'000;
        for (int i = 0; i < kSteps; ++i) {  // evenly by the logarithm
            const double k = least * std::pow(most / least, (i + 0.5) / kSteps);
            wanted += sea_spectrum(setup, k) * k * std::log(most / least) / kSteps;
        }
        double found = 0;
        for (const SeaSquare& square : sea.squares()) {
            for (const SeaPoint& p : points(square, 100)) {
                found += d(p.height) * d(p.height) / (256.0 * 256);
            }
        }
        double strong = 0;
        for (const SeaWave& w : sea.strongest(32)) {
            strong += d(w.height) * d(w.height) / 2;
        }
        std::println("wind {:.0f} m/s over {:.0f} km, {} m deep: waves of {:.3f} m, the spectrum says {:.3f}: {:+.2f} % (limit 3). Its 32 strongest waves hold {:.0f} % of the mean square, the largest square {:.1f} %",
                     std::hypot(setup.wind_east, setup.wind_south), setup.over / 1000, setup.depth, 4 * std::sqrt(found), 4 * std::sqrt(wanted), 100 * (std::sqrt(found / wanted) - 1), 100 * strong / sea.spread(), 100 * sea.squares()[0].spread() / sea.spread());
        CHECK(std::abs(std::sqrt(found / wanted) - 1) < 0.03);
    }
}

void test_waves(const Sea& sea) {
    // A single wave, watched: where its crest is after a while.
    const SeaWave w = sea.strongest(1).front();
    const double k = std::hypot(d(w.east), d(w.south)), wanted = std::sqrt(9.81 * k * std::tanh(k * 30));
    std::println("the strongest wave is {:.1f} m long and beats {:.5f} a second, on paper {:.5f}", 2 * kPi / k, w.beat, wanted);
    CHECK(std::abs(d(w.beat) / wanted - 1) < 1e-5 && w.east > 0);
    // A square with this wave alone: a narrow ring of lengths, and then the crest is followed through the transform.
    const SeaSetup deep{.wind_east = 7, .wind_south = 0, .depth = 1000};
    const float one = static_cast<float>(2 * kPi / 100);
    const SeaSquare ring(deep, 100, 64, 0.99F * one, 1.01F * one, 0);  // once round: east, west, south and north. Almost all runs east with the wind
    CHECK(ring.waves() >= 3);
    const auto along_east = [&](double seconds) {  // how high the waves along east are and where their crests: one number of a Fourier sum
        std::complex<double> sum;
        const std::vector<SeaPoint> all = points(ring, seconds);
        for (std::size_t i = 0; i < all.size(); ++i) {
            sum += d(all[i].height) * std::polar(1.0, -2 * kPi * static_cast<double>(i % 64) / 64) / 4096.0;
        }
        return sum;
    };
    // One runs with the wind and a low one against it. What they are follows from two moments, and then they are known for all others.
    const double beat = std::sqrt(9.81 * 2 * kPi / 100), quarter = kPi / 2 / beat;
    const std::complex<double> i(0, 1), first = along_east(5), second = along_east(5 + quarter), with = (first + i * second) / 2.0, against = (first - i * second) / 2.0;
    double off = 0;
    for (const double later : {1.0, 7.0, 40.0, 100.0}) {
        off = std::max(off, std::abs(along_east(5 + later) - with * std::polar(1.0, -beat * later) - against * std::polar(1.0, beat * later)) / std::abs(with));
    }
    std::println("crests 100 m apart run as omega^2 = g k says: after up to 100 s the sum is off by {:.1e} of their height (limit 1e-3); against the wind runs {:.0f} %", off, 100 * std::abs(against) / std::abs(with));
    CHECK(off < 1e-3 && std::abs(against) < 0.5 * std::abs(with));

    // Crests are pointed and troughs wide: where the water is high the points move together.
    double together = 0;
    for (const SeaPoint& p : points(sea.squares()[1], 3)) {
        together += d(p.height) * d(p.pull_east + p.pull_south);
    }
    CHECK(together < 0);
    // The slope is that of the heights.
    const SeaSquare& square = sea.squares()[1];
    const double step = 0.001;
    const SeaPoint here = square.plain(3, 7, 11), east = square.plain(3, 7 + step, 11), south = square.plain(3, 7, 11 + step);
    CHECK(std::abs(d(east.height - here.height) / step - d(here.slope_east)) < 1e-3 && std::abs(d(south.height - here.height) / step - d(here.slope_south)) < 1e-3);
    CHECK(std::abs(d(east.aside_east - here.aside_east) / step - d(here.pull_east)) < 1e-3 && std::abs(d(south.aside_south - here.aside_south) / step - d(here.pull_south)) < 1e-3 && std::abs(d(south.aside_east - here.aside_east) / step - d(here.pull_both)) < 1e-3);
}

void test_same_everywhere(const Sea& sea) {
    std::uint64_t all = 14695981039346656037U;
    for (const SeaSquare& square : sea.squares()) {
        for (const SeaPoint& p : points(square, 86'400)) {
            for (const std::uint32_t bits : std::bit_cast<std::array<std::uint32_t, 8>>(p)) {
                all = (all ^ bits) * 1099511628211U;
            }
        }
    }
    std::println("after a day all three squares are {:#x}", all);
    CHECK(all == 0x1acbb9a4623b777aU);  // written down from one computer: who gets another number has a compiler or a processor that reckons otherwise
}

void test_refuses() {
    CHECK(throws<std::invalid_argument>([] { Sea({.depth = 0}); }));
    CHECK(throws<std::invalid_argument>([] { SeaSquare({}, 10, 100, 0, 1, 0); }));
    std::vector<SeaPoint> few(3);
    CHECK(throws<std::invalid_argument>([&] { SeaSquare({}, 10, 16, 0, 1, 0).at(0, few); }));
    const Sea calm({.wind_east = 0, .wind_south = 0});
    CHECK(calm.spread() == 0 && points(calm.squares()[0], 1)[5].height == 0);
}

void bench() {
    const auto now = [] { return std::chrono::steady_clock::now(); };
    const auto ms = [](auto from, auto to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
    const auto start = now();
    const Sea sea({});
    std::println("a sea is made in {:.1f} ms", ms(start, now()));
    const SeaSquare small({}, 400, 128, 0, 0.628F, 0);
    const auto time = [&](const SeaSquare& square) {
        std::vector<SeaPoint> out(square.count() * square.count());
        std::vector<double> took;
        for (int i = 0; i < 100; ++i) {
            const auto from = now();
            square.at(i, out);
            took.push_back(ms(from, now()));
        }
        std::ranges::sort(took);
        std::println("{} m, {} x {} points, {} waves: {:.2f} ms (the fastest {:.2f})", square.edge(), square.count(), square.count(), square.waves(), took[50], took[0]);
    };
    for (const SeaSquare& square : sea.squares()) {
        time(square);
    }
    time(small);
}

}  // namespace

int main(int count, char** words) {
    if (count > 1 && std::string_view(words[1]) == "bench") {
        bench();
        return 0;
    }
    const Sea sea({.wind_east = 7, .wind_south = 2});
    test_transform();
    test_squares(sea);
    test_heights();
    test_waves(sea);
    test_refuses();
    test_same_everywhere(sea);
}
