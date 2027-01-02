// The sixteen points of a block reckoned with at once, one number of each. Every lane gives to the last bit what the same formula gives with a float, and
// sum() adds in an order of its own that is always the same: so a block comes out alike on every processor.
#pragma once

#include <cstddef>
#include <cstdint>

namespace engine::blocks {

struct Sixteen {
    using Floats [[gnu::vector_size(64)]] = float;
    using Wholes [[gnu::vector_size(64)]] = std::int32_t;
    Floats of{};
    friend Sixteen operator+(const Sixteen& a, const Sixteen& b) { return {a.of + b.of}; }
    friend Sixteen operator-(const Sixteen& a, const Sixteen& b) { return {a.of - b.of}; }
    friend Sixteen operator*(const Sixteen& a, const Sixteen& b) { return {a.of * b.of}; }
    friend Sixteen operator*(const Sixteen& a, float b) { return {a.of * b}; }
    friend Sixteen operator+(const Sixteen& a, float b) { return {a.of + b}; }
};
inline Sixteen least(const Sixteen& a, const Sixteen& b) { return {a.of < b.of ? a.of : b.of}; }
inline Sixteen most(const Sixteen& a, const Sixteen& b) { return {a.of > b.of ? a.of : b.of}; }
inline Sixteen all_sixteen(float a) { return Sixteen{} + a; }
inline Sixteen in_bounds(const Sixteen& a, float low, float high) { return most(least(a, all_sixteen(high)), all_sixteen(low)); }
inline Sixteen cut(const Sixteen& a) { return {__builtin_convertvector(__builtin_convertvector(a.of, Sixteen::Wholes), Sixteen::Floats)}; }  // what stands after the point

inline float sum(const Sixteen& a) {
    using Eight [[gnu::vector_size(32)]] = float;
    using Four [[gnu::vector_size(16)]] = float;
    const Eight e = __builtin_shufflevector(a.of, a.of, 0, 1, 2, 3, 4, 5, 6, 7) + __builtin_shufflevector(a.of, a.of, 8, 9, 10, 11, 12, 13, 14, 15);
    const Four f = __builtin_shufflevector(e, e, 0, 1, 2, 3) + __builtin_shufflevector(e, e, 4, 5, 6, 7);
    return (f[0] + f[2]) + (f[1] + f[3]);
}
inline float least_of(const Sixteen& a) {
    float out = a.of[0];
    for (std::size_t i = 1; i < 16; ++i) {
        out = a.of[i] < out ? a.of[i] : out;
    }
    return out;
}

}  // namespace engine::blocks
