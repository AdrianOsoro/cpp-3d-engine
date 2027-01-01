#include "engine/render/panes.hpp"

#include <algorithm>
#include <array>
#include <functional>

namespace engine {

namespace {

using Three = std::array<float, 3>;

Three three(Vec3 v) { return {v.x, v.y, v.z}; }

float distance(const Pane& pane) {
    const Vec3 twice = pane.low + pane.high;
    return dot(twice, twice);
}

// Some plane across an axis has all of `behind` on its far side, and `front` and the eye on the other. Then no look at `front` meets `behind` first.
bool lies_behind(const Pane& behind, const Pane& front) {
    const Three low = three(behind.low), high = three(behind.high), front_low = three(front.low), front_high = three(front.high);
    for (std::size_t i = 0; i < 3; ++i) {
        if ((high[i] <= 0 && high[i] <= front_low[i]) || (low[i] >= 0 && low[i] >= front_high[i])) {
            return true;
        }
    }
    return false;
}

// A thing is on the eye's side of a flat pane, or on the other, however far its middle is from the pane's edges. 0: that pane is not flat.
int side_of(const Pane& flat, const Pane& thing) {
    const Three low = three(flat.low), high = three(flat.high), at = three((thing.low + thing.high) * 0.5F);
    for (std::size_t i = 0; i < 3; ++i) {
        if (low[i] == high[i]) {
            return (at[i] < low[i]) == (low[i] > 0) ? 1 : -1;
        }
    }
    return 0;
}

}  // namespace

bool may_hide(const Pane& front, const Pane& behind) {
    if (front.is_thing() && behind.is_thing()) {
        return distance(front) < distance(behind);
    }
    if (lies_behind(front, behind)) {
        return false;
    }
    const int side = front.is_thing() ? side_of(behind, front) : behind.is_thing() ? -side_of(front, behind) : 0;
    return side != 0 ? side > 0 : lies_behind(behind, front) || distance(front) < distance(behind);
}

void PaneOrder::clear() {
    boxes_.clear();
    things_.clear();
}

void PaneOrder::sort_section(std::span<Pane> panes) {
    for (std::size_t i = 0; i + 1 < panes.size(); ++i) {
        const std::span<Pane> left = panes.subspan(i);
        // Next comes one that hides none of the others. If there is none they go round in a ring, and any will do.
        const auto next = std::ranges::find_if(left, [&](const Pane& one) { return std::ranges::none_of(left, [&](const Pane& other) { return &other != &one && may_hide(one, other); }); });
        if (next != left.end()) {
            std::rotate(left.begin(), next, next + 1);
        }
    }
}

void PaneOrder::add_section(std::span<const Pane> panes) { boxes_.insert(boxes_.end(), panes.begin(), panes.end()); }

void PaneOrder::add_surface(const Pane& pane) {
    const auto last = std::ranges::find_if(boxes_.rbegin(), boxes_.rend(), [&](const Pane& one) { return may_hide(pane, one); });
    boxes_.insert(last.base(), pane);
}

void PaneOrder::add_thing(const Pane& pane) { things_.push_back({pane, distance(pane), 0}); }

std::span<const Pane> PaneOrder::order() {
    std::ranges::stable_sort(things_, std::greater{}, &Placed::distance);
    all_.clear();
    const auto add = [&](const Pane& pane) {
        if (!all_.empty() && all_.back().kind == pane.kind && all_.back().block == pane.block && all_.back().first + all_.back().count == pane.first) {
            all_.back().count += pane.count;
        } else {
            all_.push_back(pane);
        }
    };
    std::size_t latest = 0;
    for (Placed& thing : things_) {
        thing.after = boxes_.size();  // the last box that it may hide
        while (thing.after > 0 && !may_hide(thing.pane, boxes_[thing.after - 1])) {
            --thing.after;
        }
        // And after all things farther away, unless a box that may hide it stands between.
        while (thing.after < latest && !may_hide(boxes_[thing.after], thing.pane)) {
            ++thing.after;
        }
        latest = std::max(latest, thing.after);
    }
    std::ranges::stable_sort(things_, {}, &Placed::after);
    std::size_t done = 0;
    for (const Placed& thing : things_) {
        for (; done < thing.after; ++done) {
            add(boxes_[done]);
        }
        add(thing.pane);
    }
    for (; done < boxes_.size(); ++done) {
        add(boxes_[done]);
    }
    return all_;
}

}  // namespace engine
