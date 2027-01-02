#include "engine/view/waves.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

#include "engine/view/noise.hpp"

namespace engine {

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kTimesRound = 6;  // a wave goes at least so often into any square but the largest

// Sines and powers of the C++ library end in other digits on other computers. These do not, and are right to 15 digits.
constexpr std::array<double, 9> parts_of(int first) {  // 1 / 0!, -1 / 2!, 1 / 4! ... or 1 / 1!, -1 / 3! ...
    std::array<double, 9> out{};
    double part = 1;
    for (int i = 0; i < 9; ++i) {
        out[static_cast<std::size_t>(i)] = part;
        part /= -(2.0 * i + first + 1) * (2.0 * i + first + 2);
    }
    return out;
}
struct Turned {
    double cosine, sine;
};
Turned turned(double turns) {
    turns -= std::floor(turns + 0.5);
    const double quarter = std::floor(4 * turns + 0.5), x = 2 * kPi * (turns - quarter / 4), x2 = x * x;  // -45 to 45 degrees
    static constexpr std::array<double, 9> kCosine = parts_of(0), kSine = parts_of(1);
    double c = kCosine[8], s = kSine[8];
    for (std::size_t i = 8; i-- > 0;) {
        c = c * x2 + kCosine[i], s = s * x2 + kSine[i];
    }
    s *= x;
    switch (static_cast<int>(quarter) & 3) {
        case 1: return {-s, c};
        case 2: return {-c, -s};
        case 3: return {s, -c};
        default: return {c, s};
    }
}
double exp_of(double x) {
    if (x < -700) {
        return 0;
    }
    const double twos = std::floor(x / std::numbers::ln2 + 0.5), rest = x - twos * std::numbers::ln2;
    double sum = 1, term = 1;
    for (int i = 1; i <= 14; ++i) {
        term *= rest / i;
        sum += term;
    }
    return std::ldexp(sum, static_cast<int>(twos));
}
double log_of(double x) {
    int twos = 0;
    double part = std::frexp(x, &twos);  // 0.5 to 1
    if (part < std::numbers::sqrt2 / 2) {
        part *= 2, --twos;
    }
    const double s = (part - 1) / (part + 1), s2 = s * s;
    double sum = 0, power = s;
    for (int i = 1; i <= 23; i += 2) {
        sum += power / i;
        power *= s2;
    }
    return 2 * sum + twos * std::numbers::ln2;
}
double power(double x, double by) { return exp_of(by * log_of(x)); }

// What the ground does to waves: how fast they are, and how much of them is left.
struct Shoal {
    double beat;          // radians a second
    double beat_grows;    // for each radian a metre: how fast their groups go
    double left;          // of their mean square
};
Shoal shoal(double k, double depth, double gravity) {
    const double kh = k * depth, down = exp_of(-2 * kh), tanh = (1 - down) / (1 + down), beat = std::sqrt(gravity * k * tanh);
    const double twice = kh > 20 ? 0 : 4 * kh * down / (1 - down * down);  // 2 kh / sinh(2 kh)
    return {beat, gravity / (2 * beat) * tanh * (1 + twice), tanh * tanh / (1 + twice)};
}

double wind_of(const SeaSetup& s) { return std::sqrt(static_cast<double>(s.wind_east) * static_cast<double>(s.wind_east) + static_cast<double>(s.wind_south) * static_cast<double>(s.wind_south)); }
double strongest_beat(const SeaSetup& s) {
    const double g = static_cast<double>(s.gravity);
    return 22 * power(g * g / (wind_of(s) * static_cast<double>(s.over)), 1.0 / 3);
}

// How much of the waves with this beat runs in which direction: cos(half the angle to the wind) to the power 2 s. The strongest waves keep closest to
// the wind. For each s the sum over all directions has to be 1, and by how much to divide for that is kept in a table.
class Spreading {
public:
    Spreading() {
        for (std::size_t i = 0; i < kSteps; ++i) {
            const double s = kLeast + static_cast<double>(i) * kStep;
            double sum = 0;
            constexpr int kAround = 128;
            for (int k = 0; k < kAround; ++k) {
                sum += lobe(turned(static_cast<double>(k) / kAround).cosine, s) * 2 * kPi / kAround;
            }
            by_[i] = 1 / sum;
        }
    }
    double of(double cosine, double beat, double strongest) const {
        const double b = beat / strongest, s = std::clamp(kMost * (b < 1 ? power(b, 5) : power(b, -2.5)), kLeast, kMost);
        const double place = (s - kLeast) / kStep;
        const std::size_t low = std::min(static_cast<std::size_t>(place), kSteps - 2);
        const double part = place - static_cast<double>(low);
        return lobe(cosine, s) * (by_[low] * (1 - part) + by_[low + 1] * part);
    }

private:
    static constexpr double kLeast = 1, kMost = 10, kStep = 0.05;
    static constexpr std::size_t kSteps = 181;
    static double lobe(double cosine, double s) { return cosine < -0.999999 ? 0 : power((1 + cosine) / 2, s); }
    std::array<double, kSteps> by_{};
};

// Sums along z, for 16 columns at once, which is what makes it quick: Cooley and Tukey, 1965. They are copied out and back, with the rows in the order of
// their bits turned round: rows that lie a power of two apart push each other out of the processor's nearest memory.
constexpr std::size_t kBeside = 16;
void add_up_along_z(std::vector<float>& all_re, std::vector<float>& all_im, std::size_t count, std::span<const float> turn) {
    std::vector<float> copied(2 * count * kBeside);
    float *const re = copied.data(), *const im = re + count * kBeside;
    const int shift = 64 - std::countr_zero(count);
    const auto turned_round = [&](std::uint64_t i) {
        i = (i & 0x5555555555555555U) << 1U | (i >> 1U & 0x5555555555555555U);
        i = (i & 0x3333333333333333U) << 2U | (i >> 2U & 0x3333333333333333U);
        i = (i & 0x0f0f0f0f0f0f0f0fU) << 4U | (i >> 4U & 0x0f0f0f0f0f0f0f0fU);
        return static_cast<std::size_t>(std::byteswap(i) >> shift);
    };
    for (std::size_t x = 0; x < count; x += kBeside) {
        const std::size_t beside = std::min(kBeside, count - x);
        bool any = false;  // the large squares hold no wave in most columns
        for (std::size_t z = 0; z < count; ++z) {
            const float *const from_re = all_re.data() + z * count + x, *const from_im = all_im.data() + z * count + x;
            const std::size_t to = turned_round(z) * kBeside;
            std::copy_n(from_re, beside, re + to), std::copy_n(from_im, beside, im + to);
            any = any || std::any_of(from_re, from_re + beside, [](float v) { return v != 0; }) || std::any_of(from_im, from_im + beside, [](float v) { return v != 0; });
        }
        if (!any) {
            continue;
        }
        for (std::size_t half = 1; half < count; half *= 2) {
            for (std::size_t from = 0; from < count; from += 2 * half) {
                for (std::size_t i = 0; i < half; ++i) {
                    const float cosine = turn[half + i], sine = turn[count + half + i];
                    float *const __restrict ar = re + (from + i) * kBeside, *const __restrict ai = im + (from + i) * kBeside, *const __restrict br = ar + half * kBeside, *const __restrict bi = ai + half * kBeside;
                    for (std::size_t k = 0; k < kBeside; ++k) {
                        const float r = br[k] * cosine - bi[k] * sine, m = br[k] * sine + bi[k] * cosine;
                        br[k] = ar[k] - r, bi[k] = ai[k] - m;
                        ar[k] += r, ai[k] += m;
                    }
                }
            }
        }
        for (std::size_t z = 0; z < count; ++z) {
            std::copy_n(re + z * kBeside, beside, all_re.data() + z * count + x), std::copy_n(im + z * kBeside, beside, all_im.data() + z * count + x);
        }
    }
}

void flip(const std::vector<float>& from, std::vector<float>& to, std::size_t count) {
    constexpr std::size_t kBlock = 16;  // so that both stay in the processor's nearest memory
    for (std::size_t z0 = 0; z0 < count; z0 += kBlock) {
        for (std::size_t x0 = 0; x0 < count; x0 += kBlock) {
            for (std::size_t z = z0; z < std::min(z0 + kBlock, count); ++z) {
                for (std::size_t x = x0; x < std::min(x0 + kBlock, count); ++x) {
                    to[x * count + z] = from[z * count + x];
                }
            }
        }
    }
}

}  // namespace

double sea_spectrum(const SeaSetup& setup, double k) {
    const double g = static_cast<double>(setup.gravity), wind = wind_of(setup);
    if (!(k > 0) || !(wind > 0)) {
        return 0;
    }
    const double strongest = strongest_beat(setup), much = 0.076 * power(wind * wind / (static_cast<double>(setup.over) * g), 0.22);
    const Shoal there = shoal(k, static_cast<double>(setup.depth), g);
    const double b = there.beat / strongest, off = (b - 1) / (b > 1 ? 0.09 : 0.07);
    const double stands_out = power(static_cast<double>(setup.sharp), exp_of(-off * off / 2));
    const double by_beat = much * g * g / power(there.beat, 5) * exp_of(-1.25 / (b * b * b * b)) * stands_out * there.left;
    return by_beat * there.beat_grows;
}

std::vector<float> turns_for(std::size_t count) {
    std::vector<float> turn(2 * count);
    for (std::size_t half = 1; half < count; half *= 2) {
        for (std::size_t i = 0; i < half; ++i) {
            const Turned t = turned(static_cast<double>(i) / static_cast<double>(2 * half));
            turn[half + i] = static_cast<float>(t.cosine), turn[count + half + i] = static_cast<float>(t.sine);
        }
    }
    return turn;
}

void add_up_waves(SeaSums& s, std::size_t count, std::span<const float> turn) {
    s.other_re.resize(s.re.size()), s.other_im.resize(s.re.size());
    add_up_along_z(s.re, s.im, count, turn);
    flip(s.re, s.other_re, count), flip(s.im, s.other_im, count);
    add_up_along_z(s.other_re, s.other_im, count, turn);
    flip(s.other_re, s.re, count), flip(s.other_im, s.im, count);
}

SeaSquare::SeaSquare(const SeaSetup& setup, float edge, std::size_t count, float from, float to, std::uint32_t kind) : edge_(edge), pointed_(setup.pointed), count_(count) {
    if (!std::has_single_bit(count) || count < 4 || count > 4096 || !(edge > 0) || !(setup.depth > 0) || !(setup.gravity > 0) || !(setup.over > 0) || !(setup.sharp >= 1) || !(wind_of(setup) < 100)) {
        throw std::invalid_argument("a sea: a number that makes no sense");
    }
    turn_ = turns_for(count);
    const double wind = wind_of(setup);
    if (!(wind > 0)) {
        return;
    }
    const Spreading spreading;
    const double one = 2 * kPi / static_cast<double>(edge), strongest = strongest_beat(setup), east = static_cast<double>(setup.wind_east) / wind, south = static_cast<double>(setup.wind_south) / wind;
    const int most = static_cast<int>(count / 2) - 1;
    for (int z = -most; z <= most; ++z) {
        for (int x = -most; x <= most; ++x) {
            const double round = std::sqrt(static_cast<double>(x * x + z * z)), k = round * one;
            if (round == 0 || k < static_cast<double>(from) || k >= static_cast<double>(to)) {
                continue;
            }
            // A wave stands for all those that go nearly as often round. The long ones differ much from one to the next, so they are asked for in many places.
            const int fine = round < 24 ? 4 : 1;
            double sum = 0;
            for (int i = 0; i < fine * fine; ++i) {
                const double kx = (x + (i % fine + 0.5) / fine - 0.5) * one, kz = (z + (i / fine + 0.5) / fine - 0.5) * one, kk = std::sqrt(kx * kx + kz * kz);  // NOLINT(bugprone-integer-division): which row
                const double beat = shoal(kk, static_cast<double>(setup.depth), static_cast<double>(setup.gravity)).beat;
                sum += sea_spectrum(setup, kk) / kk * spreading.of((kx * east + kz * south) / kk, beat, strongest);
            }
            const double square = sum / (fine * fine) * one * one;  // its part of the mean square of the heights: half of its height's square
            if (!(square > 1e-16)) {  // a hundredth of a thousandth of a millimetre
                continue;
            }
            const double beat = shoal(k, static_cast<double>(setup.depth), static_cast<double>(setup.gravity)).beat;
            waves_.push_back({x, z, static_cast<float>(beat / (2 * kPi)), static_cast<float>(std::sqrt(square / 2)), chance(x, z, setup.chance * 8 + kind)});
            spread_ += square;
        }
    }
}

void SeaSquare::at(double seconds, std::span<SeaPoint> out) const {
    const std::size_t all = count_ * count_;
    if (out.size() != all) {
        throw std::invalid_argument("a sea: not as many places as points");
    }
    // Eight real numbers a point are four complex ones: what is real of the first goes with what is imaginary of the second.
    std::array<SeaSums, 4> sums;
    for (SeaSums& s : sums) {
        s.re.assign(all, 0), s.im.assign(all, 0);
    }
    const double one = 2 * kPi / static_cast<double>(edge_);
    const auto wrapped = [&](int times) { return static_cast<std::size_t>(times < 0 ? times + static_cast<int>(count_) : times); };
    for (const Wave& w : waves_) {
        const Turned t = turned(static_cast<double>(w.start) - static_cast<double>(w.beat) * seconds);
        const float re = w.half * static_cast<float>(t.cosine), im = w.half * static_cast<float>(t.sine);
        const double kx = w.east * one, kz = w.south * one, k = std::sqrt(kx * kx + kz * kz), p = static_cast<double>(pointed_);
        const auto here = wrapped(w.south) * count_ + wrapped(w.east), there = wrapped(-w.south) * count_ + wrapped(-w.east);
        // Each field is the height times a number that is real (`real`) or times i (`by_i`); the wave that goes the other way round has the same, mirrored.
        const auto add = [&](SeaSums& s, float first_real, float first_i, float second_real, float second_i) {
            const float ar = first_real * re - first_i * im, ai = first_real * im + first_i * re, br = second_real * re - second_i * im, bi = second_real * im + second_i * re;
            s.re[here] += ar - bi, s.im[here] += ai + br;
            s.re[there] += ar + bi, s.im[there] += br - ai;
        };
        const auto f = [](double v) { return static_cast<float>(v); };
        add(sums[0], 1, 0, f(-kx * kz / k * p), 0);                 // height, pull_both
        add(sums[1], 0, f(kx / k * p), 0, f(kz / k * p));           // aside
        add(sums[2], 0, f(kx), 0, f(kz));                           // slope
        add(sums[3], f(-kx * kx / k * p), 0, f(-kz * kz / k * p), 0);  // pull_east, pull_south
    }
    for (SeaSums& s : sums) {
        add_up_waves(s, count_, turn_);
    }
    for (std::size_t i = 0; i < all; ++i) {
        out[i] = {.aside_east = sums[1].re[i], .height = sums[0].re[i], .aside_south = sums[1].im[i], .pull_both = sums[0].im[i],
                  .slope_east = sums[2].re[i], .slope_south = sums[2].im[i], .pull_east = sums[3].re[i], .pull_south = sums[3].im[i]};
    }
}

SeaPoint SeaSquare::plain(double seconds, double east, double south) const {
    std::array<double, 8> sum{};
    const double one = 2 * kPi / static_cast<double>(edge_), p = static_cast<double>(pointed_);
    for (const Wave& w : waves_) {
        const Turned t = turned((w.east * east + w.south * south) / static_cast<double>(edge_) - static_cast<double>(w.beat) * seconds + static_cast<double>(w.start));
        const double kx = w.east * one, kz = w.south * one, k = std::sqrt(kx * kx + kz * kz), c = 2 * static_cast<double>(w.half) * t.cosine, s = 2 * static_cast<double>(w.half) * t.sine;
        sum[0] -= kx / k * p * s, sum[1] += c, sum[2] -= kz / k * p * s, sum[3] -= kx * kz / k * p * c;
        sum[4] -= kx * s, sum[5] -= kz * s, sum[6] -= kx * kx / k * p * c, sum[7] -= kz * kz / k * p * c;
    }
    const auto f = [&](std::size_t i) { return static_cast<float>(sum[i]); };
    return {f(0), f(1), f(2), f(3), f(4), f(5), f(6), f(7)};
}

SeaWave SeaSquare::told(const Wave& w) const {
    const double one = 2 * kPi / static_cast<double>(edge_);
    return {static_cast<float>(w.east * one), static_cast<float>(w.south * one), static_cast<float>(2 * kPi * static_cast<double>(w.beat)), 2 * w.half, static_cast<float>(2 * kPi * static_cast<double>(w.start))};
}

Sea::Sea(const SeaSetup& setup) {
    float from = 0;
    for (std::size_t i = 0; i < kEdges.size(); ++i) {
        const float to = i + 1 < kEdges.size() ? static_cast<float>(kTimesRound * 2 * kPi) / kEdges[i + 1] : 1e9F;
        squares_.emplace_back(setup, kEdges[i], kPoints, from, to, static_cast<std::uint32_t>(i));
        from = to;
    }
}

double Sea::spread() const {
    double all = 0;
    for (const SeaSquare& s : squares_) {
        all += s.spread();
    }
    return all;
}

std::vector<SeaWave> Sea::strongest(std::size_t count) const {
    std::vector<SeaWave> out;
    for (const SeaSquare& s : squares_) {
        for (const SeaSquare::Wave& w : s.waves_) {
            out.push_back(s.told(w));
        }
    }
    std::ranges::stable_sort(out, std::ranges::greater{}, &SeaWave::height);  // of two as high the first, on every computer
    out.resize(std::min(count, out.size()));
    return out;
}

}  // namespace engine
