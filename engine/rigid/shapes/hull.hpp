// A convex hull: the smallest solid without dents that holds all given points, as if a skin were drawn tight round them. For stones, tools, furniture and all
// that is no box, ball or capsule. What has dents or holes is made of several. It is made once, and as many bodies as you like may share it.
//
// The same points give the same hull to the last bit, in whatever order they come and on whatever computer.
//
// How it lies in memory is meant for finding where two hulls touch, which asks three things over and over:
//   - Which corner lies farthest that way? All x stand side by side, then all y, all z, and each row is filled up to a multiple of eight, so that eight
//     corners at once are asked and nobody has to count. For 32 corners that is four goes, quicker than walking from corner to corner.
//   - How far is the other one beyond each face? The same for the directions and limits of the faces.
//   - Which pairs of edges could be nearest to each other? An edge knows its two faces. Seen from the middle of a ball on which every face is the point to which
//     it looks, an edge is the arc between its two, and only edges whose arcs cross count (Gregorius, "The Separating Axis Test between Convex Polyhedra", GDC
//     2013). Each edge stands here once, not once for each side, and in four bytes, so all edges of a hull of 32 corners lie in six lines of the cache.
// It is kept about the middle of its weight and along its own axes of inertia, so a body needs no second place for it.
#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "engine/base/rotation.hpp"
#include "engine/rigid/shapes/weight.hpp"

namespace engine::rigid {

class Hull {
public:
    static constexpr int kMostCorners = 64, kMostFaces = 2 * kMostCorners - 4, kMostEdges = 3 * kMostCorners - 6;  // the last two follow from the first (Euler)
    static constexpr int kCorners = 32;  // as many as are plenty for most things

    // With more than `most` corners (4 to 64) it keeps those that matter most: again and again the point that lies farthest outside. off() says what that cost.
    // Throws std::invalid_argument, and says why, if a point is not finite, if they all lie in one place, on one line or in one plane, or as good as that for
    // the rounding of their coordinates, and if the hull would be shorter than 0.01 mm or longer than 100 km, or too thin for a float to hold its inertia.
    // 32 points take 0.2 ms, 2000 take 4 to 8, and 100,000 a third of a second: large clouds belong into the loading, or into a job, never into a step.
    explicit Hull(std::span<const Vec3> points, int most = kCorners);

    struct Edge {
        std::uint8_t from, to;     // corners
        std::uint8_t left, right;  // faces, as seen from outside by who goes from `from` to `to`
    };
    int corners() const { return corners_; }
    int faces() const { return faces_; }
    int edges() const { return edges_; }
    Vec3 corner(int i) const { return {x_[at(i)], y_[at(i)], z_[at(i)]}; }
    Vec3 out(int face) const { return {out_x_[at(face)], out_y_[at(face)], out_z_[at(face)]}; }  // length 1
    float limit(int face) const { return limit_[at(face)]; }  // no corner has a dot(out, corner) above it
    Edge edge(int i) const { return edge_[at(i)]; }
    // The corners of a face, anticlockwise as seen from outside, and for each the edge from there to the next.
    std::span<const std::uint8_t> round(int face) const { return std::span(round_).subspan(from_[at(face)], from_[at(face) + 1] - from_[at(face)]); }
    std::span<const std::uint8_t> round_edges(int face) const { return std::span(round_edge_).subspan(from_[at(face)], from_[at(face) + 1] - from_[at(face)]); }

    // For eight at once. Beyond the last one the first is repeated.
    static constexpr int kRowOfCorners = kMostCorners, kRowOfFaces = (kMostFaces + 7) / 8 * 8;
    std::array<std::span<const float>, 3> corner_rows() const { return {x_, y_, z_}; }
    std::array<std::span<const float>, 4> face_rows() const { return {out_x_, out_y_, out_z_, limit_}; }

    // How the points that were given lie in it: of a point p it is lies().put(p). A model at `where` is a body at where * inverse(lies()).
    Local lies() const { return lies_; }
    double volume() const { return volume_; }   // m3
    Weight weight(float density) const;  // about its middle and its axes. Of this hull, not of what was given: a round stone of 32 corners is too light, see off()
    Vec3 outside() const { return outside_; }   // of its corners the farthest from the middle along each axis
    float reach() const { return reach_; }      // and the farthest of all
    float thinnest() const { return thinnest_; }  // half the smallest distance between a face and what lies opposite

    // How far the farthest of the points that were given lies outside, in metres. Without thinning out that is at most 6 millionths of the largest coordinate.
    float off() const { return off_; }
    bool thinned() const { return thinned_; }  // `most` corners were not enough for all that sticks out

private:
    static constexpr std::size_t at(int i) { return static_cast<std::size_t>(i); }

    alignas(32) std::array<float, kRowOfCorners> x_{}, y_{}, z_{};
    alignas(32) std::array<float, kRowOfFaces> out_x_{}, out_y_{}, out_z_{}, limit_{};
    std::array<Edge, kMostEdges> edge_{};
    std::array<std::uint16_t, kMostFaces + 1> from_{};
    std::array<std::uint8_t, 2 * kMostEdges> round_{}, round_edge_{};
    int corners_ = 0, faces_ = 0, edges_ = 0;
    Local lies_;
    double volume_ = 0;
    Vec3 inertia_;  // for a density of 1
    Vec3 outside_;
    float reach_ = 0, thinnest_ = 0, off_ = 0;
    bool thinned_ = false;
};

Solid solid_of(const Hull& hull);  // that looks at it, and does not keep it

}  // namespace engine::rigid
