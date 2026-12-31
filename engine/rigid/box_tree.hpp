// Which of many boxes lie on a way or near a place, without looking at them all: a tree of boxes, each round the two below it. Of 1,000 boxes a question
// meets about 20. Boxes come, go and move at any time; one that moves only a little stays where it is, since each is kept a little larger.
//
// It is laid out for the processor's memory: a node has 32 bytes, and the two below a node lie side by side in one line of 64, so that one fetch
// answers for both.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine::rigid {

struct Box {
    float x0, y0, z0, x1, y1, z1;
};
static_assert(sizeof(Box) == 24);

// Places are doubles and these are not: the box is made larger by more than rounding may have made it smaller, also 300 km out. That is a quarter
// of a millimetre for each kilometre, and only sums and products, which the compiler does for several numbers at once.
inline Box box_round(const Place& low, const Place& high) {
    constexpr float kRounds = 0x1p-22f;
    const auto below = [](double at) { const float is = static_cast<float>(at); return is - std::abs(is) * kRounds; };
    const auto above = [](double at) { const float is = static_cast<float>(at); return is + std::abs(is) * kRounds; };
    return {below(low.x), below(low.y), below(low.z), above(high.x), above(high.y), above(high.z)};
}

inline bool touch_each_other(const Box& a, const Box& b) {
    return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1 && a.z0 <= b.z1 && b.z0 <= a.z1;
}

class BoxTree {
public:
    static constexpr std::uint32_t kNone = UINT32_MAX;
    static constexpr float kLarger = 0.1f;  // metres at each side

    // `what` is a small number that the caller chooses, such as a body's slot.
    void put(std::uint32_t what, const Box& box);  // new, or it has moved. Then nothing is done as long as it is within its larger box
    void take_out(std::uint32_t what);
    bool has(std::uint32_t what) const { return what < leaf_of_.size() && leaf_of_[what] != kNone; }
    std::size_t size() const { return count_; }
    int deepest() const { return root_ == kNone ? 0 : depth(root_); }

    // Calls use(what) for each whose larger box touches this one, in no order that means anything.
    template <typename Use>
    void touching(const Box& box, Use&& use) const {
        const auto meets = [&](const Node& n) { return n.x0 <= box.x1 && n.x1 >= box.x0 && n.y0 <= box.y1 && n.y1 >= box.y0 && n.z0 <= box.z1 && n.z1 >= box.z0 ? 0.0f : kNever; };
        walk(meets, [&](std::uint32_t what) { return use(what), 1.0f; });
    }

    // Calls use(what) for each that a ball touches on its straight way, about from near to far. It gives back how much of the way still counts, from 0
    // to 1: what is found makes the rest shorter.
    template <typename Use>
    void on_way(const Place& from, Vec3 way, float radius, Use&& use) const {
        const Vec3 start{static_cast<float>(from.x), static_cast<float>(from.y), static_cast<float>(from.z)};
        const float wide = radius + unsure(start);
        // A way that does not lead along an axis at all is divided by next to nothing instead of by nothing: 0 times endless would be no number.
        const auto one_by = [](float v) { return 1 / (std::abs(v) < 1e-20f ? std::copysign(1e-20f, v) : v); };
        const Vec3 per{one_by(way.x), one_by(way.y), one_by(way.z)};
        const auto enters_at = [&](const Node& n) {
            const float ax = (n.x0 - wide - start.x) * per.x, bx = (n.x1 + wide - start.x) * per.x;
            const float ay = (n.y0 - wide - start.y) * per.y, by = (n.y1 + wide - start.y) * per.y;
            const float az = (n.z0 - wide - start.z) * per.z, bz = (n.z1 + wide - start.z) * per.z;
            const float enters = std::max(std::max(std::min(ax, bx), std::min(ay, by)), std::max(std::min(az, bz), 0.0f));
            const float leaves = std::min(std::min(std::max(ax, bx), std::max(ay, by)), std::max(az, bz));
            return enters <= leaves ? enters : kNever;
        };
        walk(enters_at, use);
    }

private:
    // A leaf has kLeaf in `below`, and `other` is what it stands for. Otherwise its two are below and below + 1.
    static constexpr std::uint32_t kLeaf = UINT32_MAX;
    static constexpr float kNever = 2;  // beyond the end of any way
    struct Node {
        float x0, y0, z0, x1, y1, z1;
        std::uint32_t below = kLeaf, other = kNone;
    };
    static_assert(sizeof(Node) == 32);
    struct alignas(64) Two {
        std::array<Node, 2> node;
    };

    static float unsure(Vec3 at) { return (std::abs(at.x) + std::abs(at.y) + std::abs(at.z)) * 2.4e-7f; }  // what a float may be off there
    const Node& node(std::uint32_t at) const { return twos_[at >> 1].node[at & 1]; }
    Node& node(std::uint32_t at) { return twos_[at >> 1].node[at & 1]; }

    // `enters` says at what part of the way a node begins to count, or kNever. The nearer of two comes first.
    template <typename Enters, typename Use>
    void walk(const Enters& enters, Use&& use) const {
        struct Later {
            std::uint32_t at;
            float enters;
        };
        std::array<Later, kDeepest> later;
        std::size_t many = 0;
        float counts = 1;
        if (root_ == kNone || enters(node(root_)) > counts) {
            return;
        }
        std::uint32_t at = root_;
        for (;;) {
            const Node& here = node(at);
            if (here.below == kLeaf) {
                counts = use(here.other);
            } else {
                Later near{here.below, enters(node(here.below))}, far{here.below + 1, enters(node(here.below + 1))};
                if (far.enters < near.enters) {
                    std::swap(near, far);
                }
                if (far.enters <= counts) {
                    later[many++] = far;
                }
                if (near.enters <= counts) {
                    at = near.at;
                    continue;
                }
            }
            do {  // what waited may lie behind what was found meanwhile
                if (many == 0) {
                    return;
                }
                --many;
            } while (later[many].enters > counts);
            at = later[many].at;
        }
    }

    static constexpr std::size_t kDeepest = 128;  // that is enough for more than anybody can store, since no side is kMostLean deeper than its brother
    static constexpr int kMostLean = 8;

    std::uint32_t new_two();
    void insert(std::uint32_t what, const Box& box);
    void refit(std::uint32_t from);
    void settle(std::uint32_t at);      // its two have changed: its own box, and those it is known by
    void swap(std::uint32_t one, std::uint32_t two);
    void balance(std::uint32_t at);
    void tighten(std::uint32_t at);
    int depth(std::uint32_t at) const { return depth_[at]; }

    std::vector<Two> twos_;
    std::vector<std::uint32_t> above_;   // of each node the one it hangs on
    std::vector<std::uint8_t> depth_;    // 1 for a leaf
    std::vector<std::uint32_t> free_;    // twos that nobody uses
    std::vector<std::uint32_t> leaf_of_; // of each `what`
    std::uint32_t root_ = kNone;
    std::size_t count_ = 0;
};

}  // namespace engine::rigid
