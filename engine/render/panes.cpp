#include "engine/render/panes.hpp"

#include <algorithm>
#include <array>
#include <bit>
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
// Asked a hundred thousand times for a picture, so without a branch.
bool lies_behind(const Pane& behind, const Pane& front) {
    const auto along = [](float low, float high, float front_low, float front_high) { return static_cast<int>(high <= std::min(front_low, 0.0F)) | static_cast<int>(low >= std::max(front_high, 0.0F)); };
    return (along(behind.low.x, behind.high.x, front.low.x, front.high.x) | along(behind.low.y, behind.high.y, front.low.y, front.high.y) | along(behind.low.z, behind.high.z, front.low.z, front.high.z)) != 0;
}

Pane round(const Pane& a, const Pane& b) {
    return {.low = {std::min(a.low.x, b.low.x), std::min(a.low.y, b.low.y), std::min(a.low.z, b.low.z)}, .high = {std::max(a.high.x, b.high.x), std::max(a.high.y, b.high.y), std::max(a.high.z, b.high.z)}};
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
    constexpr std::size_t kMost = 64;  // bits. The glass of a section lies in 24 groups at most, and then there is its water
    panes = panes.first(std::min(panes.size(), kMost));
    std::array<std::uint64_t, kMost> hides{};  // of each, which others it may hide
    for (std::size_t i = 0; i < panes.size(); ++i) {
        for (std::size_t k = 0; k < i; ++k) {  // as may_hide(), for both ways at once
            const bool is_behind = lies_behind(panes[i], panes[k]), is_before = lies_behind(panes[k], panes[i]);
            const bool nearer = is_behind == is_before && distance(panes[i]) < distance(panes[k]);
            hides[i] |= std::uint64_t{!is_behind && (is_before || nearer)} << k;
            hides[k] |= std::uint64_t{!is_before && (is_behind || !nearer)} << i;
        }
    }
    late_.assign(panes.begin(), panes.end());  // as they were told
    std::uint64_t left = panes.empty() ? 0 : ~std::uint64_t{0} >> (kMost - panes.size());
    for (Pane& place : panes) {
        // Next comes one that hides none of the others. If there is none they go round in a ring, and any will do.
        std::size_t next = static_cast<std::size_t>(std::countr_zero(left));
        for (std::uint64_t rest = left; rest != 0; rest &= rest - 1) {
            if (const auto one = static_cast<std::size_t>(std::countr_zero(rest)); (hides[one] & left) == 0) {
                next = one;
                break;
            }
        }
        place = late_[next];
        left &= ~(std::uint64_t{1} << next);
    }
}

void PaneOrder::add_section(std::span<const Pane> panes) { boxes_.insert(boxes_.end(), panes.begin(), panes.end()); }

// What it may hide comes before it. Whatever stands among that and may hide the surface comes after it, and then so does all that may hide one of those.
void PaneOrder::add_surface(const Pane& pane) {
    const auto last = std::ranges::find_if(boxes_.rbegin(), boxes_.rend(), [&](const Pane& one) { return may_hide(pane, one); }).base();
    late_.clear();
    Pane all;  // round late_
    std::size_t questions = 100'000;  // a part of a millisecond. After that some far panes may be tinted in the wrong order
    const auto hides_late = [&](const Pane& one) {
        if (late_.empty() || lies_behind(one, all)) {
            return false;
        }
        const std::size_t asked = std::min(questions, late_.size());
        questions -= asked;
        return std::ranges::any_of(std::span(late_).first(asked), [&](const Pane& late) { return may_hide(one, late); });
    };
    auto stays = boxes_.begin();
    for (auto one = boxes_.begin(); one != last; ++one) {
        if (!may_hide(pane, *one) && (may_hide(*one, pane) || hides_late(*one))) {
            all = late_.empty() ? *one : round(all, *one);
            late_.push_back(*one);
        } else {
            *stays++ = *one;
        }
    }
    std::ranges::copy(late_, stays);
    boxes_.insert(stays, pane);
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
    // Neighbours in the list are mostly neighbours in the world. So whole groups of them are passed at once, where a box round them says enough.
    constexpr std::size_t kGroup = 16;
    groups_.clear();
    for (std::size_t i = 0; !things_.empty() && i < boxes_.size(); ++i) {
        if (i % kGroup == 0) {
            groups_.push_back(boxes_[i]);
        } else {
            groups_.back() = round(groups_.back(), boxes_[i]);
        }
    }
    std::size_t latest = 0;
    for (Placed& thing : things_) {
        thing.after = boxes_.size();  // the last box that it may hide
        while (thing.after > 0) {
            const std::size_t group = (thing.after - 1) / kGroup;
            if ((thing.after % kGroup == 0 || thing.after == boxes_.size()) && lies_behind(thing.pane, groups_[group])) {
                thing.after = group * kGroup;
            } else if (!may_hide(thing.pane, boxes_[thing.after - 1])) {
                --thing.after;
            } else {
                break;
            }
        }
        // And after all things farther away, unless a box that may hide it stands between.
        while (thing.after < latest) {
            if (thing.after % kGroup == 0 && thing.after + kGroup <= latest && lies_behind(groups_[thing.after / kGroup], thing.pane)) {
                thing.after += kGroup;
            } else if (!may_hide(boxes_[thing.after], thing.pane)) {
                ++thing.after;
            } else {
                break;
            }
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
