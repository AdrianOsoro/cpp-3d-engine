#include "engine/things/near.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr std::size_t kBlock = 4096, kSmallestSide = 16, kLargestSide = 1024;

}  // namespace

// First by row of squares, then each row by itself. Both are counting sorts: they keep the order of equals, so the result
// never depends on the threads.
void NearGrid::sort(Jobs& jobs) {
    const std::size_t count = unsorted_.size();
    if (count >= 0xffffffff || !(square_ > 0)) {
        throw std::invalid_argument("a grid of things needs a width of squares, and has room for four thousand million things");
    }
    side_ = kSmallestSide;
    while (side_ < kLargestSide && side_ * side_ < count * 2) {  // or things far away from each other share too many squares
        side_ *= 2;
    }
    // A few thousand are sorted before the other threads have woken up.
    const auto for_each = [&](std::size_t many, const auto& work) {
        if (count > kBlock) {
            jobs.for_each(many, work);
        } else {
            for (std::size_t i = 0; i < many; ++i) {
                work(i);
            }
        }
    };
    const std::size_t blocks = (count + kBlock - 1) / kBlock;
    by_row_.resize(count);
    sorted_.resize(count);
    starts_.assign(side_ * side_ + 1, static_cast<std::uint32_t>(count));
    counts_.assign(blocks * side_, 0);
    const auto each_of = [&](std::size_t block, auto use) {
        for (std::size_t i = block * kBlock; i < std::min(count, (block + 1) * kBlock); ++i) {
            use(unsorted_[i]);
        }
    };
    for_each(blocks, [&](std::size_t block) {
        std::uint32_t* const rows = counts_.data() + block * side_;
        each_of(block, [&](const Entry& entry) { ++rows[in_grid(entry.at.z)]; });
    });
    std::uint32_t sum = 0;
    std::vector<std::uint32_t> row_starts(side_ + 1);
    for (std::size_t row = 0; row < side_; ++row) {
        row_starts[row] = sum;
        for (std::size_t block = 0; block < blocks; ++block) {
            sum += std::exchange(counts_[block * side_ + row], sum);
        }
    }
    row_starts[side_] = sum;
    for_each(blocks, [&](std::size_t block) {
        std::uint32_t* const next = counts_.data() + block * side_;
        each_of(block, [&](const Entry& entry) { by_row_[next[in_grid(entry.at.z)]++] = entry; });
    });
    constexpr std::size_t kRowsInAJob = 8;
    for_each(side_ / kRowsInAJob, [&](std::size_t job) {
        std::array<std::uint32_t, kLargestSide> next;
        for (std::size_t row = job * kRowsInAJob; row < (job + 1) * kRowsInAJob; ++row) {
            const std::uint32_t from = row_starts[row], to = row_starts[row + 1];
            std::fill_n(next.begin(), side_, 0U);
            for (std::uint32_t i = from; i < to; ++i) {
                ++next[in_grid(by_row_[i].at.x)];
            }
            std::uint32_t at = from;
            for (std::size_t x = 0; x < side_; ++x) {
                starts_[row * side_ + x] = at;
                at += std::exchange(next[x], at);
            }
            for (std::uint32_t i = from; i < to; ++i) {
                sorted_[next[in_grid(by_row_[i].at.x)]++] = by_row_[i];
            }
        }
    });
}

}  // namespace engine
