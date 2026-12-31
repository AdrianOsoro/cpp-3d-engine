// Many who share one map and want ways from it. They wait in a row, one search goes on after another, and in no step do all of them together look at more
// than so many new places. So a hundred who set out at once cost no picture, they only wait a moment.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

#include "engine/rigid/people/way_map.hpp"

namespace engine::rigid {

class WayQueue {
public:
    explicit WayQueue(const WayRules& rules = {}) : map_(rules) {}

    void ask(std::uint32_t who) {
        if (!waits(who)) {
            row_.push_back(who);
        }
    }
    bool waits(std::uint32_t who) const { return std::ranges::find(row_, who) != row_.end(); }
    void changed(Place middle, float reach) {  // something was put down or taken away there
        map_.forget(middle, reach);
        searches_ = false;                     // what is being searched has seen it as it was
    }

    // `ends_of(who)`: the places from and to, asked when the search begins. `take(who, Way)`: it is found, or as near as one gets.
    template <typename EndsOf, typename Take>
    void step(const World& world, std::size_t places, const EndsOf& ends_of, const Take& take) {
        while (places > 0 && !row_.empty()) {
            const std::uint32_t who = row_.front();
            if (!searches_) {
                const std::pair<Place, Place> ends = ends_of(who);
                if (!map_.begin(world, ends.first, ends.second)) {
                    std::rotate(row_.begin(), row_.begin() + 1, row_.end());  // in the air or in a throng: later
                    return;
                }
                searches_ = true;
            }
            const std::size_t before = map_.known();
            if (map_.go_on(world, places) == SearchEnd::searching) {
                return;
            }
            places -= std::min(places, map_.known() - before + kForOne);
            row_.pop_front();
            searches_ = false;
            take(who, map_.way(world));
        }
    }

private:
    static constexpr std::size_t kForOne = 30;  // what making one way out of the places counts
    WayMap map_;
    std::deque<std::uint32_t> row_;
    bool searches_ = false;
};

}  // namespace engine::rigid
