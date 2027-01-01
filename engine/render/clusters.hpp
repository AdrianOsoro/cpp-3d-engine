// A shape cut into small patches of triangles that lie together, each with a ball round it and the directions in which its triangles look: whoever draws can leave out
// those that are out of sight, or turned away, or behind something, without asking every triangle.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "engine/view/shape.hpp"

namespace engine {

inline constexpr std::size_t kClusterCorners = 64, kClusterTriangles = 124;  // as many as mesh shaders like; 124 triangles of three bytes fill 372 and so end on a word

struct Cluster {
    std::uint32_t first_corner = 0, first_triangle = 0;  // in Clusters
    std::uint32_t corners = 0, triangles = 0;            // how many
    Vec3 middle;                                         // of the ball, which has all its corners in it
    float radius = 0;
    Vec3 axis{0, 1, 0};                                  // the middle of the directions in which its triangles look ...
    float spread = 1;                                    // ... and the sine of the largest angle between that and any of them; 1: too many to ever be turned away all together
};
struct Clusters {
    std::vector<Cluster> clusters;
    std::vector<std::uint32_t> corners;                    // which corner of the shape
    std::vector<std::array<std::uint8_t, 3>> triangles;    // which of its cluster's corners. All triangles of the shape, each in one cluster and turned as it was
};
// Best after in_cache_order(), for it begins where the shape's list begins. Of a shape that bends with bones the balls and directions are those in which it was modelled. Throws
// std::invalid_argument if the shape does not fit (must_fit). `looks` gets how often it read an entry in the list of a corner's triangles, which is most of the work: it grows with the triangles, and
// not with their square, even if all of them have one corner in common.
Clusters clusters_of(const Shape& shape, std::uint64_t* looks = nullptr);

// Whether every triangle of it is seen from behind, from there. Both in the shape's own measures. True only if it is sure. A shape that is drawn larger in one way than in another needs the eye brought
// into its measures, not the cluster into the world's.
bool is_turned_away(const Cluster& cluster, Vec3 eye);

}  // namespace engine
