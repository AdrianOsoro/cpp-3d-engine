#include "engine/render/panes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <tuple>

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

Placement into_box(const Placement& at, Vec3 low, Vec3 high) {
    const Vec3 half = (high - low) * 0.5F, middle = at.put((low + high) * 0.5F);
    const Mat3 edges = flipped({{at.turned({half.x, 0, 0}), at.turned({0, half.y, 0}), at.turned({0, 0, half.z})}});
    constexpr float kFlat = 1e-3F;  // metres
    if (std::abs(determinant(edges)) < kFlat * kFlat * kFlat || std::ranges::any_of(flipped(edges).row, [](Vec3 edge) { return dot(edge, edge) < kFlat * kFlat; })) {
        return kHoldsNothing;
    }
    const Mat3 back = inverse(edges);
    const Vec3 shift{-dot(back.row[0], middle), -dot(back.row[1], middle), -dot(back.row[2], middle)};
    return {{back.row[0].x, back.row[0].y, back.row[0].z, shift.x, back.row[1].x, back.row[1].y, back.row[1].z, shift.y, back.row[2].x, back.row[2].y, back.row[2].z, shift.z}};
}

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
    asked_ = 0;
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
    constexpr std::size_t kMost = 100'000;  // of a picture: a part of a millisecond. After that some panes behind water may be tinted in the wrong order
    const auto hides_late = [&](const Pane& one) {
        if (late_.empty() || lies_behind(one, all)) {
            return false;
        }
        const std::size_t asked = std::min(kMost - asked_, late_.size());
        asked_ += asked;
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

void PaneOrder::add_thing(const Pane& pane, const Placement& into) {
    const float by = std::abs(determinant({{Vec3{into.m[0], into.m[1], into.m[2]}, Vec3{into.m[4], into.m[5], into.m[6]}, Vec3{into.m[8], into.m[9], into.m[10]}}}));
    things_.push_back({.pane = pane, .into = into, .distance = distance(pane), .size = by > 0 ? 1 / by : 0, .number = things_.size()});
}

// How far a thing's box reaches along the world's axes.
namespace {
struct Reach {
    Three middle, half;
};
Reach reach_of(const Placement& into) {
    const auto& m = into.m;
    const Mat3 back = inverse({{Vec3{m[0], m[1], m[2]}, Vec3{m[4], m[5], m[6]}, Vec3{m[8], m[9], m[10]}}});
    const Vec3 shift{m[3], m[7], m[11]};
    const auto half = [](Vec3 row) { return std::abs(row.x) + std::abs(row.y) + std::abs(row.z); };
    return {.middle = {-dot(back.row[0], shift), -dot(back.row[1], shift), -dot(back.row[2], shift)}, .half = {half(back.row[0]), half(back.row[1]), half(back.row[2])}};
}
}  // namespace

// First what is outside all that is round the eye, then the largest thing round the eye, then what is in that but not in the next, and so on: who sits in a tram sees
// its windows behind the bottle before him, and the street behind the windows. In each part from far to near; but a thing with others in it, seen from
// outside, waits for the nearest of them. All are put in a row first, along that axis
// on which they lie farthest apart, so that each asks only those that lie where it reaches.
void PaneOrder::sort_things() {
    const auto smaller = [&](const Placed& a, const Placed& b) { return std::tie(a.size, a.number) < std::tie(b.size, b.number); };
    const auto middle = [](const Placed& one) { return (one.pane.low + one.pane.high) * 0.5F; };
    holders_.clear();
    for (std::size_t i = 0; i < things_.size(); ++i) {
        if (things_[i].size > 0) {
            holders_.push_back(i);
        }
    }
    std::ranges::sort(holders_, [&](std::size_t a, std::size_t b) { return smaller(things_[a], things_[b]); });
    for (Placed& one : things_) {
        one.deep = 0, one.distance = distance(one.pane);
    }
    Three low{1e30F, 1e30F, 1e30F}, wide{};
    for (Three high{-1e30F, -1e30F, -1e30F}; const Placed& one : things_) {
        const Three at = three(middle(one));
        for (std::size_t k = 0; k < 3; ++k) {
            low[k] = std::min(low[k], at[k]), high[k] = std::max(high[k], at[k]), wide[k] = high[k] - low[k];
        }
    }
    const auto axis = static_cast<std::size_t>(std::ranges::max_element(wide) - wide.begin());
    along_.clear();
    for (std::size_t i = 0; !holders_.empty() && i < things_.size(); ++i) {
        along_.push_back({three(middle(things_[i]))[axis], static_cast<std::uint32_t>(i)});
    }
    std::ranges::sort(along_, {}, &At::along);
    for (const std::size_t i : holders_) {  // the small ones first, so that what a thing waits for has been told itself
        Placed& holder = things_[i];
        const bool round_eye = holds(holder.into, {});
        const Reach reach = reach_of(holder.into);
        const float at_middle = reach.middle[axis], half = reach.half[axis] + 1e-3F + 1e-5F * std::abs(at_middle);  // what numbers of this size are off by; holds() decides
        for (auto at = std::ranges::lower_bound(along_, at_middle - half, {}, &At::along); at != along_.end() && at->along <= at_middle + half; ++at) {
            Placed& one = things_[at->thing];
            if (holds(holder.into, middle(one)) && smaller(one, holder)) {
                if (round_eye) {
                    one.deep += 2;
                } else {
                    holder.distance = std::min(holder.distance, one.distance);
                }
            }
        }
        holder.deep += round_eye ? 1 : 0;
    }
    std::ranges::sort(things_, [](const Placed& a, const Placed& b) { return std::tie(a.deep, b.distance, a.size, a.number) < std::tie(b.deep, a.distance, b.size, b.number); });
}

std::span<const Pane> PaneOrder::order() {
    sort_things();
    all_.clear();
    const auto add = [&](const Pane& pane) {
        if (!all_.empty() && all_.back().kind == pane.kind && all_.back().block == pane.block && all_.back().first + all_.back().count == pane.first) {
            all_.back().count += pane.count;
        } else {
            all_.push_back(pane);
        }
    };
    // Neighbours in the list are mostly neighbours in the world. So whole groups of them are passed at once, where a box round them says enough.
    constexpr std::size_t kGroup = 16, kLarge = kGroup * kGroup;
    const auto put_round = [](std::vector<Pane>& groups, std::size_t size, std::size_t i, const Pane& box) {
        if (i % size == 0) {
            groups.push_back(box);
        } else {
            groups.back() = round(groups.back(), box);
        }
    };
    groups_.clear(), large_.clear(), planes_.clear();
    for (std::size_t i = 0; !things_.empty() && i < boxes_.size(); ++i) {
        put_round(groups_, kGroup, i, boxes_[i]);
        put_round(large_, kLarge, i, boxes_[i]);
        const Three low = three(boxes_[i].low), high = three(boxes_[i].high);
        const auto axis = static_cast<std::uint32_t>(low[0] == high[0] ? 0 : low[1] == high[1] ? 1 : low[2] == high[2] ? 2 : 3);
        planes_.push_back({axis, axis < 3 ? low[axis] : 0});
    }
    // What is round the eye stands before all that it does not hold, and behind the rest. The others as may_hide() says; but on which side of a flat pane a thing is,
    // as side_of(), is asked a million times with much glass in view, so it comes first and from a short list.
    Three middle{};  // of the thing
    const auto side = [&](std::size_t box) { return planes_[box].axis == 3 ? 0 : (middle[planes_[box].axis] < planes_[box].at) == (planes_[box].at > 0) ? 1 : -1; };
    const auto hides = [&](const Placed& thing, std::size_t box) {
        if (thing.round_eye()) {
            return !holds(thing.into, (boxes_[box].low + boxes_[box].high) * 0.5F);
        }
        const int where = side(box);
        return where > 0 ? !lies_behind(thing.pane, boxes_[box]) : where == 0 && may_hide(thing.pane, boxes_[box]);
    };
    const auto hidden = [&](const Placed& thing, std::size_t box) {
        if (thing.round_eye()) {
            return !hides(thing, box);
        }
        const int where = side(box);
        return where < 0 ? !lies_behind(boxes_[box], thing.pane) : where == 0 && may_hide(boxes_[box], thing.pane);
    };
    std::size_t latest = 0;
    for (Placed& thing : things_) {
        middle = three((thing.pane.low + thing.pane.high) * 0.5F);
        thing.after = boxes_.size();  // the last box that it may hide
        const auto whole = [&](std::size_t size) { return thing.after % size == 0 || thing.after == boxes_.size(); };
        while (thing.after > 0) {
            if (const std::size_t group = (thing.after - 1) / kLarge; whole(kLarge) && lies_behind(thing.pane, large_[group])) {
                thing.after = group * kLarge;
            } else if (const std::size_t few = (thing.after - 1) / kGroup; whole(kGroup) && lies_behind(thing.pane, groups_[few])) {
                thing.after = few * kGroup;
            } else if (!hides(thing, thing.after - 1)) {
                --thing.after;
            } else {
                break;
            }
        }
        // And after all things farther away, unless a box that may hide it stands between.
        while (thing.after < latest) {
            if (thing.after % kLarge == 0 && thing.after + kLarge <= latest && lies_behind(large_[thing.after / kLarge], thing.pane)) {
                thing.after += kLarge;
            } else if (thing.after % kGroup == 0 && thing.after + kGroup <= latest && lies_behind(groups_[thing.after / kGroup], thing.pane)) {
                thing.after += kGroup;
            } else if (!hidden(thing, thing.after)) {
                ++thing.after;
            } else {
                break;
            }
        }
        latest = std::max(latest, thing.after);
    }
    std::size_t rank = 0;
    std::ranges::for_each(things_, [&](Placed& thing) { thing.number = rank++; });
    std::ranges::sort(things_, [](const Placed& a, const Placed& b) { return std::tie(a.after, a.number) < std::tie(b.after, b.number); });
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
