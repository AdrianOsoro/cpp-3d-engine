// A way that leads from place to place of a net has far more corners than it needs. This leaves out those that one can go past in a straight line.
#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace engine {

// Which of `count` points stay, the first and the last among them. `straight(from, to)`: whether one gets from the one to the other without those between;
// it is only asked for points that are not neighbours. Asking is dear, so it looks 2, 4, 8 points ahead and then halves what is between, and does not
// try every one: now and then a corner stays that could go.
template <typename Straight>
std::vector<std::size_t> corners_that_stay(std::size_t count, Straight&& straight) {
    std::vector<std::size_t> kept;
    for (std::size_t at = 0; at < count;) {
        kept.push_back(at);
        std::size_t good = at + 1, bad = count;
        for (std::size_t ahead = 2; at + ahead < bad || good + 1 < bad; ahead *= 2) {
            const std::size_t to = std::min(at + ahead, bad - 1);
            if (!straight(at, to)) {
                bad = to;
                break;
            }
            good = to;
        }
        while (good + 1 < bad) {
            const std::size_t middle = good + (bad - good) / 2;
            (straight(at, middle) ? good : bad) = middle;
        }
        at = good;
    }
    return kept;
}

}  // namespace engine
