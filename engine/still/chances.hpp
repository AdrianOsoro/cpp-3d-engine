// The chance numbers of one path. They look like chance, but all paths of one pixel together lie evenly: where one is, the next ones are not. So the grain of a
// picture goes sooner than with real chance. Sobol's numbers, scrambled as Owen says, by the quick way of B. Burley, "Practical Hash-based Owen Scrambling"
// (JCGT 2020). It is best when the paths of a pixel are 2, 4, 8, 16 ... many.
//
// Which numbers a path gets depends on nothing but its pixel, its number and the seed: so a picture is the same with any number of threads.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace engine::still {

constexpr std::uint32_t stirred(std::uint32_t n) {  // near numbers become far ones
    n = (n ^ n >> 16) * 0x7feb352dU;
    n = (n ^ n >> 15) * 0x846ca68bU;
    return n ^ n >> 16;
}
constexpr std::uint32_t stirred(std::uint32_t a, std::uint32_t b) { return stirred(a ^ (stirred(b) + 0x9e3779b9U + (a << 6) + (a >> 2))); }

constexpr std::uint32_t upside_down(std::uint32_t n) {  // its first bit becomes the last
    n = n << 16 | n >> 16;
    n = (n & 0x00ff00ffU) << 8 | (n & 0xff00ff00U) >> 8;
    n = (n & 0x0f0f0f0fU) << 4 | (n & 0xf0f0f0f0U) >> 4;
    n = (n & 0x33333333U) << 2 | (n & 0xccccccccU) >> 2;
    return (n & 0x55555555U) << 1 | (n & 0xaaaaaaaaU) >> 1;
}

class Chances {
public:
    Chances(int x, int y, std::uint32_t path, std::uint32_t seed) : path_(path), own_(stirred(stirred(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y)), seed)) {}

    float one() { return next<1>()[0]; }  // from 0 to less than 1
    std::array<float, 2> two() { return next<2>(); }

private:
    static constexpr std::size_t kTogether = 4;  // so many numbers of a path lie evenly with each other; the next four know nothing of them
    using Ways = std::array<std::array<std::uint32_t, 32>, kTogether>;
    // For each bit of a path's number, what it changes in each of the four. The first is the bits backwards; the others come from the three simplest polynomials.
    static constexpr Ways ways() {
        struct Begins {
            std::size_t degree;
            std::uint32_t inner;
            std::array<std::uint32_t, 3> first;
        };
        constexpr std::array<Begins, kTogether - 1> kBegins{{{1, 0, {1, 0, 0}}, {2, 1, {1, 3, 0}}, {3, 1, {1, 3, 1}}}};
        Ways out{};
        for (std::size_t bit = 0; bit < 32; ++bit) {
            out[0][bit] = 1U << (31 - bit);
        }
        for (std::size_t i = 0; i < kBegins.size(); ++i) {
            const auto& [degree, inner, first] = kBegins[i];
            std::array<std::uint32_t, 32> m{};
            for (std::size_t bit = 0; bit < 32; ++bit) {
                if (bit < degree) {
                    m[bit] = first[bit];
                } else {
                    m[bit] = m[bit - degree] ^ m[bit - degree] << degree;
                    for (std::size_t k = 1; k < degree; ++k) {
                        m[bit] ^= (inner >> (degree - 1 - k) & 1U) * (m[bit - k] << k);
                    }
                }
                out[i + 1][bit] = m[bit] << (31 - bit);
            }
        }
        return out;
    }
    // Each bit is turned over or not, as all the bits above it say. Worked out on the number upside down, where a product does just that.
    static constexpr std::uint32_t scrambled(std::uint32_t n, std::uint32_t by) {
        n = upside_down(n);
        n ^= n * 0x2d5a4ca6U;
        n += by;
        n *= (by >> 15 ^ by) | 1U;
        n ^= n * 0x53c9a37aU;
        n ^= n * 0x1b87359cU;
        return upside_down(n);
    }

    template <std::size_t kMany>
    std::array<float, kMany> next() {
        if (used_ + kMany > kTogether) {
            used_ = 0;
            four_ = stirred(own_, ++fours_);
            at_ = scrambled(path_, four_);
        }
        std::array<float, kMany> out;
        for (float& one : out) {
            static constexpr Ways kWays = ways();
            std::uint32_t number = 0;
            for (std::uint32_t left = at_, bit = 0; left != 0; left >>= 1U, ++bit) {
                number ^= (left & 1U) * kWays[used_][bit];
            }
            one = static_cast<float>(scrambled(number, stirred(four_, static_cast<std::uint32_t>(used_) + 1)) >> 8) * 0x1p-24F;
            ++used_;
        }
        return out;
    }

    std::uint32_t path_, own_, four_ = 0, at_ = 0, fours_ = 0;
    std::size_t used_ = kTogether;
};

}  // namespace engine::still
