#include "engine/view/halved.hpp"

#include <algorithm>

namespace engine {

namespace {

// Along one side: which old points a new one covers, and how much of each. They add up to 1.
struct Share {
    std::size_t first;
    std::vector<float> parts;
};
std::vector<Share> shares(int from, int to) {
    std::vector<Share> out;
    const double each = static_cast<double>(from) / to;
    for (int i = 0; i < to; ++i) {
        const double begin = i * each, end = std::min((i + 1) * each, static_cast<double>(from));
        Share share{static_cast<std::size_t>(begin), {}};
        for (auto old = static_cast<int>(share.first); old < from && old < end; ++old) {
            share.parts.push_back(static_cast<float>((std::min(end, old + 1.0) - std::max(begin, static_cast<double>(old))) / each));
        }
        out.push_back(std::move(share));
    }
    return out;
}

// With even sides each new point is the mean of four old ones: the same to the last bit, and no shares to look up.
void halve_even(const Numbers& from, Numbers& to) {
    const std::size_t row = kNumbersEach * static_cast<std::size_t>(from.width);
    for (std::size_t y = 0; y < static_cast<std::size_t>(to.height); ++y) {
        const float* const above = from.all.data() + 2 * y * row;
        const float* const below = above + row;
        float* const out = to.all.data() + y * (row / 2);
        for (std::size_t x = 0; x < row / 2; x += kNumbersEach) {
            for (std::size_t k = 0; k < kNumbersEach; ++k) {
                out[x + k] = above[2 * x + k] * 0.25F + above[2 * x + kNumbersEach + k] * 0.25F + below[2 * x + k] * 0.25F + below[2 * x + kNumbersEach + k] * 0.25F;
            }
        }
    }
}

}  // namespace

Numbers halved(const Numbers& from) {
    Numbers to{std::max(from.width / 2, 1), std::max(from.height / 2, 1), {}};
    to.all.resize(kNumbersEach * static_cast<std::size_t>(to.width) * static_cast<std::size_t>(to.height));
    if (from.width % 2 == 0 && from.height % 2 == 0) {
        halve_even(from, to);
        return to;
    }
    const std::vector<Share> across = shares(from.width, to.width), down = shares(from.height, to.height);
    std::size_t next = 0;
    for (const Share& rows : down) {
        for (const Share& columns : across) {
            for (std::size_t y = 0; y < rows.parts.size(); ++y) {
                for (std::size_t x = 0; x < columns.parts.size(); ++x) {
                    const std::size_t at = kNumbersEach * ((rows.first + y) * static_cast<std::size_t>(from.width) + columns.first + x);
                    for (std::size_t k = 0; k < kNumbersEach; ++k) {
                        to.all[next + k] += from.all[at + k] * rows.parts[y] * columns.parts[x];
                    }
                }
            }
            next += kNumbersEach;
        }
    }
    return to;
}

}  // namespace engine
