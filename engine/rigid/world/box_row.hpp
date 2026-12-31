// The boxes of things that all move, in one row by where they begin along x. The row is one piece of memory that the processor reads ahead, and from one
// step to the next its order hardly changes, so that it costs less to tidy it up than to keep a tree right. For what stands still there is box_tree.hpp.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/rigid/world/box_tree.hpp"

namespace engine::rigid {

// Each goes back past those that belong behind it: as good as nothing to do if hardly any have overtaken another.
template <typename T, typename Before>
void sort_nearly_sorted(std::vector<T>& row, const Before& before) {
    for (std::size_t i = 1; i < row.size(); ++i) {
        if (!before(row[i], row[i - 1])) {
            continue;
        }
        const T one = row[i];
        std::size_t to = i;
        for (; to > 0 && before(one, row[to - 1]); --to) {
            row[to] = row[to - 1];
        }
        row[to] = one;
    }
}

class BoxRow {
public:
    struct Entry {
        Box box;
        std::uint32_t what;
    };

    void add(std::uint32_t what) { row_.push_back({{}, what}), is_new_ = true; }  // it counts from the next renew() on
    void take_out(std::uint32_t what) {
        std::erase_if(row_, [&](const Entry& one) { return one.what == what; });
    }
    // Drops all for which stays(what) is false, asks box_of(what) for all others, and puts them in order again.
    template <typename Stays, typename BoxOf>
    void renew(const Stays& stays, const BoxOf& box_of) {
        std::erase_if(row_, [&](const Entry& one) { return !stays(one.what); });
        widest_ = 0;
        for (Entry& one : row_) {
            one.box = box_of(one.what);
            widest_ = std::max(widest_, one.box.x1 - one.box.x0);
        }
        const auto before = [](const Entry& a, const Entry& b) { return a.box.x0 < b.box.x0; };
        if (is_new_) {
            std::ranges::sort(row_, before);
        } else {
            sort_nearly_sorted(row_, before);
        }
        is_new_ = false;
    }
    std::span<const Entry> all() const { return row_; }

    // Calls use(what) for each whose box touches this one.
    template <typename Use>
    void touching(const Box& box, Use&& use) const {
        // A little more than the widest: the subtraction rounds too.
        const float from = box.x0 - widest_ * 1.0001f - std::abs(box.x0) * 1e-6f;
        for (auto one = std::ranges::lower_bound(row_, from, {}, [](const Entry& e) { return e.box.x0; }); one != row_.end() && one->box.x0 <= box.x1; ++one) {
            if (touch_each_other(one->box, box)) {
                use(one->what);
            }
        }
    }

private:
    std::vector<Entry> row_;
    bool is_new_ = false;  // has somebody come who may belong anywhere?
    float widest_ = 0;
};

}  // namespace engine::rigid
