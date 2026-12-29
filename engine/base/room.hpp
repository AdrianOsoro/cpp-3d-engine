// Gives out places in a long row of equal things and takes them back, for memory that cannot be moved about, such as a
// graphics card's. It only keeps the books: it never touches the memory itself.
#pragma once

#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace engine {

class Room {
public:
    explicit Room(std::uint32_t size) : size_(size) {
        if (size > 0) {
            add(0, size);
        }
    }

    // `count` places in a row, or nothing if no gap is long enough. Takes the smallest gap that fits, so that long ones
    // stay whole for those who need them.
    std::optional<std::uint32_t> take(std::uint32_t count) {
        const auto gap = by_length_.lower_bound({count, 0});
        if (count == 0 || gap == by_length_.end()) {
            return std::nullopt;
        }
        const auto [length, from] = *gap;
        remove(from, length);
        if (length > count) {
            add(from + count, length - count);
        }
        used_ += count;
        return from;
    }

    // Exactly what take() returned, with the same count.
    void give_back(std::uint32_t from, std::uint32_t count) {
        used_ -= count;
        // Gaps that touch become one.
        const auto after = by_place_.lower_bound(from);
        if (after != by_place_.end() && after->first == from + count) {
            const std::uint32_t length = after->second;
            remove(from + count, length);
            count += length;
        }
        if (const auto next = by_place_.lower_bound(from); next != by_place_.begin()) {
            const auto [place, length] = *std::prev(next);
            if (place + length == from) {
                remove(place, length);
                from = place;
                count += length;
            }
        }
        add(from, count);
    }

    std::uint32_t size() const { return size_; }
    std::uint32_t used() const { return used_; }
    std::uint32_t longest_gap() const { return by_length_.empty() ? 0 : by_length_.rbegin()->first; }
    std::size_t gaps() const { return by_place_.size(); }

private:
    void add(std::uint32_t from, std::uint32_t length) {
        by_place_.emplace(from, length);
        by_length_.emplace(length, from);
    }
    void remove(std::uint32_t from, std::uint32_t length) {
        by_place_.erase(from);
        by_length_.erase({length, from});
    }

    std::uint32_t size_, used_ = 0;
    std::map<std::uint32_t, std::uint32_t> by_place_;               // where a gap begins, and its length
    std::set<std::pair<std::uint32_t, std::uint32_t>> by_length_;  // the same gaps as length and beginning
};

}  // namespace engine
