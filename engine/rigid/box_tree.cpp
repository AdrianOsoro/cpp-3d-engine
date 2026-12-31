#include "engine/rigid/box_tree.hpp"

#include <cmath>
#include <limits>

#include "engine/base/must.hpp"

namespace engine::rigid {

namespace {

float below(double v) {
    const auto f = static_cast<float>(v);
    return static_cast<double>(f) > v ? std::nextafter(f, -std::numeric_limits<float>::infinity()) : f;
}
float above(double v) {
    const auto f = static_cast<float>(v);
    return static_cast<double>(f) < v ? std::nextafter(f, std::numeric_limits<float>::infinity()) : f;
}
template <typename B>
float surface(const B& b) {
    const float x = b.x1 - b.x0, y = b.y1 - b.y0, z = b.z1 - b.z0;
    return x * y + y * z + z * x;
}
template <typename A, typename B>
Box both(const A& a, const B& b) {
    return {std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::min(a.z0, b.z0), std::max(a.x1, b.x1), std::max(a.y1, b.y1), std::max(a.z1, b.z1)};
}

}  // namespace

Box box_round(const Place& low, const Place& high) { return {below(low.x), below(low.y), below(low.z), above(high.x), above(high.y), above(high.z)}; }

std::uint32_t BoxTree::new_two() {
    if (!free_.empty()) {
        const std::uint32_t two = free_.back();
        free_.pop_back();
        return two;
    }
    twos_.emplace_back();
    above_.resize(2 * twos_.size(), kNone), depth_.resize(2 * twos_.size(), 1);
    return static_cast<std::uint32_t>(2 * (twos_.size() - 1));
}

void BoxTree::put(std::uint32_t what, const Box& box) {
    if (what >= leaf_of_.size()) {
        leaf_of_.resize(what + 1, kNone);
    }
    if (leaf_of_[what] != kNone) {
        const Node& now = node(leaf_of_[what]);
        const bool within = now.x0 <= box.x0 && now.y0 <= box.y0 && now.z0 <= box.z0 && now.x1 >= box.x1 && now.y1 >= box.y1 && now.z1 >= box.z1;
        // One that was fast and lies still keeps the long box of its way otherwise.
        if (within && surface(now) <= 4 * surface(Box{box.x0 - kLarger, box.y0 - kLarger, box.z0 - kLarger, box.x1 + kLarger, box.y1 + kLarger, box.z1 + kLarger})) {
            return;
        }
        take_out(what);
    }
    insert(what, {box.x0 - kLarger, box.y0 - kLarger, box.z0 - kLarger, box.x1 + kLarger, box.y1 + kLarger, box.z1 + kLarger});
    ++count_;
}

// Each node hangs in a pair. The root is the first of a pair whose second is empty.
void BoxTree::insert(std::uint32_t what, const Box& box) {
    const auto leaf = [&](std::uint32_t at) {
        node(at) = {box.x0, box.y0, box.z0, box.x1, box.y1, box.z1, kLeaf, what};
        depth_[at] = 1, leaf_of_[what] = at;
    };
    if (root_ == kNone) {
        root_ = new_two();
        above_[root_] = kNone;
        leaf(root_);
        return;
    }
    // Down to the one with which it makes the smallest new surface: a way meets a box as often as its surface is large.
    std::uint32_t at = root_;
    while (node(at).below != kLeaf) {
        const std::uint32_t two = node(at).below;
        const float whole = surface(both(node(at), box)), grows = whole - surface(node(at));
        const auto costs = [&](std::uint32_t one) {
            const float with = surface(both(node(one), box));
            return grows + (node(one).below == kLeaf ? with : with - surface(node(one)));
        };
        const float first = costs(two), second = costs(two + 1);
        if (whole < first && whole < second) {
            break;
        }
        at = first <= second ? two : two + 1;
    }
    // What was there moves down into a new pair, and the new one beside it.
    const std::uint32_t two = new_two();
    node(two) = node(at);
    depth_[two] = depth_[at], above_[two] = at, above_[two + 1] = at;
    if (node(two).below == kLeaf) {
        leaf_of_[node(two).other] = two;
    } else {
        above_[node(two).below] = above_[node(two).below + 1] = two;
    }
    leaf(two + 1);
    node(at).below = two, node(at).other = kNone;
    refit(at);
}

void BoxTree::take_out(std::uint32_t what) {
    if (!has(what)) {
        return;
    }
    const std::uint32_t leaf = leaf_of_[what], over = above_[leaf];
    leaf_of_[what] = kNone;
    --count_;
    if (over == kNone) {
        free_.push_back(root_);
        root_ = kNone;
        return;
    }
    const std::uint32_t two = leaf & ~1u, brother = leaf ^ 1u;
    node(over) = node(brother);
    depth_[over] = depth_[brother];
    if (node(over).below == kLeaf) {
        leaf_of_[node(over).other] = over;
    } else {
        above_[node(over).below] = above_[node(over).below + 1] = over;
    }
    free_.push_back(two);
    if (above_[over] != kNone) {
        refit(above_[over]);
    }
}

void BoxTree::settle(std::uint32_t at) {
    const std::uint32_t two = node(at).below;
    const Box all = both(node(two), node(two + 1));
    Node& here = node(at);
    here.x0 = all.x0, here.y0 = all.y0, here.z0 = all.z0, here.x1 = all.x1, here.y1 = all.y1, here.z1 = all.z1;
    depth_[at] = static_cast<std::uint8_t>(std::max(depth_[two], depth_[two + 1]) + 1);
}

void BoxTree::refit(std::uint32_t from) {
    for (std::uint32_t at = from; at != kNone; at = above_[at]) {
        const int lean = depth_[node(at).below + 1] - depth_[node(at).below];
        lean < -kMostLean || lean > kMostLean ? balance(at) : tighten(at);
        settle(at);
    }
    ENGINE_MUST(depth_[root_] <= static_cast<int>(kDeepest));
}

// Two nodes change places with all that hangs on them.
void BoxTree::swap(std::uint32_t one, std::uint32_t two) {
    std::swap(node(one), node(two));
    std::swap(depth_[one], depth_[two]);
    for (const std::uint32_t moved : {one, two}) {
        if (node(moved).below == kLeaf) {
            leaf_of_[node(moved).other] = moved;
        } else {
            above_[node(moved).below] = above_[node(moved).below + 1] = moved;
        }
    }
}

// The deeper side gives its deeper half away. It makes the tree no better for those who ask, and only keeps it from becoming a list.
void BoxTree::balance(std::uint32_t at) {
    const std::uint32_t two = node(at).below;
    const std::uint32_t deep = depth_[two + 1] > depth_[two] ? two + 1 : two, halves = node(deep).below;
    swap(depth_[halves] >= depth_[halves + 1] ? halves : halves + 1, deep ^ 1u);
    settle(deep);
}

// If one of its two changes places with a half of the other, that other one may become smaller: does the best of the four such changes, if any helps.
void BoxTree::tighten(std::uint32_t at) {
    const std::uint32_t two = node(at).below;
    float most = 0;
    std::uint32_t down = kNone, up = kNone;
    for (const std::uint32_t side : {two, two + 1}) {
        if (node(side).below == kLeaf) {
            continue;
        }
        const std::uint32_t halves = node(side).below, brother = side ^ 1u;
        const float now = surface(node(side));
        for (const std::uint32_t half : {halves, halves + 1}) {
            if (const float saves = now - surface(both(node(brother), node(half ^ 1u))); saves > most) {
                most = saves, down = brother, up = half;
            }
        }
    }
    if (down != kNone) {
        swap(up, down);
        settle(down ^ 1u);
    }
}

}  // namespace engine::rigid
