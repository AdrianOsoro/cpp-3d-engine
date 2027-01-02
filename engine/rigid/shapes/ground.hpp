// Ground that never moves: any surface of triangles, such as hills, a road, a bridge, or a whole level from a modelling program. Bodies lie, roll
// and slide on it. It has one side: a triangle's corners go anticlockwise as seen from where bodies are.
//
// The triangles are sorted into a tree of boxes, so that a body asks only those near it.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/rigid/shapes/touch.hpp"

namespace engine::rigid {

class Ground {
public:
    // Three numbers of `corners` for each triangle. Neighbours have to share their corners, by number or by place: how a surface goes on
    // beyond an edge decides whether anything can catch there. Triangles without area are left out. Throws std::invalid_argument if a number
    // has no corner or a corner is not finite.
    Ground(std::span<const Vec3> corners, std::span<const std::uint32_t> triangles);

    std::size_t triangles() const { return triangles_.size(); }
    Vec3 low() const { return low_; }  // the box round all of it
    Vec3 high() const { return high_; }

    // Where a body touches it, one Touch for each direction in which it is pushed: in a valley there are two. `at` is the body's middle. All
    // as the ground sees it; `on_a` counts from the ground's origin. They are added to `out`.
    void touch(const Solid& body, Quat turn, Vec3 at, float reach, std::vector<Touch>& out, Fine fine = {}) const;

    // Something thin goes from `from` by `way`. The part of the way after which it is `core` metres before a face: 0 if it is nearer from the
    // start, 1 if it never is. What comes from behind passes.
    float stops(Vec3 from, Vec3 way, float core, Vec3* out = nullptr, Fine fine = {}) const;  // `out`: gets the way that the triangle faces, if one stops it
    // A ball whose middle flies that way: the part of it after which it touches a face, an edge or a corner. `out` points from there to its middle.
    float stops_ball(Vec3 from, Vec3 way, float radius, Vec3* out = nullptr) const;

private:
    struct Triangle {
        std::array<std::uint32_t, 3> corner;
        Vec3 out;  // length 1
    };
    struct Node {
        Vec3 low, high;
        std::uint32_t first = 0, count = 0;  // triangles, or with count 0 the first of two nodes side by side
    };
    void build(std::uint32_t node, std::uint32_t first, std::uint32_t count);
    void find_neighbours();
    // Calls action(number) for each triangle whose box meets this one.
    template <typename Action>
    void near(Vec3 low, Vec3 high, const Action& action) const;
    // Does the surface nowhere rise beyond this corner, along `away`? Only then can it push that way there. `level`: the sine of what is no rise yet.
    bool sticks_out(std::uint32_t corner, Vec3 away, float level) const;
    bool sticks_out(std::uint32_t one, std::uint32_t two, Vec3 away, float level) const;  // the same for the edge between two
    bool may_push(const Triangle& t, int one, int two, Vec3 away) const;  // from its corner `one`, or if there is a `two` from the edge between them
    Touch touch_capsule(std::uint32_t triangle, Vec3 line, float skin, Vec3 at, float reach, Fine fine) const;
    Touch touch_ball(std::uint32_t triangle, float radius, Vec3 at, float reach, Fine fine) const;
    Touch touch_box(std::uint32_t triangle, const std::array<Vec3, 3>& axis, Vec3 half, Vec3 at, float reach, Fine fine) const;

    std::vector<Vec3> corners_;
    std::vector<Triangle> triangles_;
    std::vector<Node> nodes_;
    std::vector<std::uint32_t> neighbours_, neighbours_from_;  // of corner i: from neighbours_from_[i] to neighbours_from_[i + 1]
    Vec3 low_, high_;
};

}  // namespace engine::rigid
