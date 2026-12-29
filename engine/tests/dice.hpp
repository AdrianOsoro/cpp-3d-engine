// A small fixed stream of numbers (xorshift) for tests: random enough, and the same on every machine.
#pragma once

#include <cstdint>

struct Dice {
    std::uint32_t state = 2463534242;
    std::uint32_t next(std::uint32_t below) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state % below;
    }
};
