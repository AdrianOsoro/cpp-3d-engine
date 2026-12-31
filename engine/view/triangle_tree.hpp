// Which triangle a ray meets first, and whether it meets any: a tree of boxes over triangles that stand still. Of 50,000 triangles a ray meets the boxes
// of about 40 and three or four of them themselves.
//
// It is laid out for the processor's memory: a node has 32 bytes and the two below it lie side by side, so one line of 64 answers for both; and the
// triangles lie in the order in which the tree comes to them, with what a ray wants to know of them already worked out.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine {

class TriangleTree {
public:
    static constexpr std::uint32_t kNone = UINT32_MAX;
    struct Hit {
        float far = 0;                 // so many times as far as `way` is long
        std::uint32_t which = kNone;   // of the triangles as they were given; kNone: it meets nothing
    };

    TriangleTree() = default;
    // Three corners each. Throws std::invalid_argument if they are not, or one is not finite.
    explicit TriangleTree(std::span<const Vec3> corners);

    std::size_t size() const { return triangles_.size(); }
    // The first one from there on, no further than `most`, from whichever side.
    Hit first(Vec3 from, Vec3 way, float most) const;
    bool any(Vec3 from, Vec3 way, float most) const;  // quicker, since the first that is found will do

private:
    struct Node {
        std::array<float, 3> low;
        std::uint32_t first;  // the left one of the two below it, or its first triangle
        std::array<float, 3> high;
        std::uint32_t count;  // of its triangles; 0: it has two nodes below
    };
    static_assert(sizeof(Node) == 32);
    struct Triangle {
        Vec3 corner, to_second, to_third;
        std::uint32_t which;
    };
    struct Building;
    void split(Building& all, std::uint32_t node);
    template <bool kAny>
    Hit look(Vec3 from, Vec3 way, float most) const;

    std::vector<Node> nodes_;
    std::vector<Triangle> triangles_;
};

}  // namespace engine
