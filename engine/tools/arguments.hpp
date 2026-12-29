// Small helpers that the engine's tools share.
#pragma once

#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/timing.hpp"

namespace tools {

// "1,-2,3.5"
inline std::vector<double> numbers(std::string_view text) {
    std::vector<double> out;
    while (!text.empty()) {
        const std::string_view part = text.substr(0, text.find(','));
        double value = 0;
        if (std::from_chars(part.data(), part.data() + part.size(), value).ptr != part.data() + part.size() || part.empty()) {
            throw std::invalid_argument("not a number: " + std::string(part));
        }
        out.push_back(value);
        text.remove_prefix(std::min(text.size(), part.size() + 1));
    }
    return out;
}

// The quickest of several rounds: what the work itself needs, without what other programs took.
template <typename Work>
double best_ms(int rounds, Work work) {
    double best = 1e30;
    for (int i = 0; i < rounds; ++i) {
        const engine::Stopwatch watch;
        work();
        best = std::min(best, watch.milliseconds());
    }
    return best;
}

}  // namespace tools
