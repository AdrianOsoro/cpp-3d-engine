// Inside of collapse(): what it knows of the surface while it makes it simpler. collapse_surface.cpp finds what lies round a point and what may be done there, collapse.cpp
// what it costs, and does it.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <queue>
#include <span>
#include <vector>

#include "engine/render/collapse.hpp"
#include "engine/render/exact.hpp"
#include "engine/render/joined.hpp"
#include "engine/view/shape.hpp"

namespace engine {

class Collapser {
public:
    Collapser(std::span<const Shape* const> shapes, const JoinedShapes& all, const CollapseLimits& limits) : shapes_(shapes), all_(all), limits_(limits), most_(std::max(limits.cost, Collapses::kRounding)) {}
    Collapses run();

private:
    static constexpr std::uint32_t kNone = JoinedShapes::kNone;
    static constexpr double kFar = std::numeric_limits<double>::infinity();
    static constexpr std::size_t kMostRound = 128;  // triangles round one point. More make long thin ones, and a fan of a million would make every step as slow as all together

    struct Quadric {  // the sum of squared distances to planes, as a polynomial of the place
        double xx = 0, xy = 0, xz = 0, yy = 0, yz = 0, zz = 0, x = 0, y = 0, z = 0, one = 0, weight = 0;
        void add_plane(Exact3 n, double off, double by) {
            xx += by * n.x * n.x, xy += by * n.x * n.y, xz += by * n.x * n.z, yy += by * n.y * n.y, yz += by * n.y * n.z, zz += by * n.z * n.z;
            x += by * n.x * off, y += by * n.y * off, z += by * n.z * off, one += by * off * off;
        }
        void add(const Quadric& o) {
            xx += o.xx, xy += o.xy, xz += o.xz, yy += o.yy, yz += o.yz, zz += o.zz, x += o.x, y += o.y, z += o.z, one += o.one, weight += o.weight;
        }
        double at(Exact3 p) const {  // the mean over all the surface that it stands for
            const double sum = p.x * (xx * p.x + 2 * (xy * p.y + xz * p.z + x)) + p.y * (yy * p.y + 2 * (yz * p.z + y)) + p.z * (zz * p.z + 2 * z) + one;
            return weight > 0 ? std::max(sum / weight, 0.0) : 0;
        }
    };

    struct Look {  // what is seen at a corner besides its place
        Exact3 normal;
        std::array<double, 2> picture{};  // in parts of JoinedShapes::size, so that how far it slides can be compared with how far it moves
    };

    struct LookExtra {  // the same of ShapeExtra
        std::array<double, 2> picture{};
        std::array<double, 4> colour{1, 1, 1, 1};
    };

    struct Use {  // of an edge by a triangle
        std::uint32_t other = 0;      // the point at its other end
        std::uint32_t own = 0, far = 0;  // the corners at both ends
        std::uint32_t place = 0;      // of the triangle in the star
        bool leaves = false;          // whether the triangle goes from the point to the other, or comes back
        bool paired = false;
    };
    struct Triangle {  // all that a step asks about one lies together, for most of the time goes into fetching it from memory
        std::array<std::uint32_t, 3> corner, point;
        std::array<std::uint32_t, 3> next;  // for each of its points the next slot in the chain of all triangles there. A slot is three times the number of a triangle, and which of its corners
        bool gone() const { return corner[0] == JoinedShapes::kNone; }
    };
    struct Ray {  // a triangle at a point, seen from there
        std::uint32_t slot = 0;       // three times its number, and which of its corners is here
        std::uint32_t own = 0, second = 0, third = 0;      // its corners
        std::uint32_t second_point = 0, third_point = 0;
        Exact3 out;                   // twice its area long
        bool flat = false;
    };
    struct Wish {
        double key = 0;         // as in Choice
        std::uint32_t who = 0;  // a point, or how many points there are and a piece on top
        std::uint32_t number = 0;
        friend bool operator<(const Wish& a, const Wish& b) { return a.key != b.key ? a.key > b.key : a.who > b.who; }  // the queue gives the largest first
    };
    struct Partner {
        std::uint32_t own = 0, far = 0;  // a corner at the point, and the one that would take its place
    };
    struct Choice {
        double cost = kFar, key = kFar;  // what it costs; and by what it is chosen: of two that cost the same the shorter step goes first
        std::uint32_t onto = kNone;
        double looks = 0;
    };

    void read_looks();
    void begin();
    void weigh();
    bool star(std::uint32_t point, std::vector<Ray>& out);
    void look_out(std::uint32_t point, std::vector<Ray>& rays) const;
    Exact3 outward(std::uint32_t a, std::uint32_t b, std::uint32_t c) const { return cross(all_.points[b] - all_.points[a], all_.points[c] - all_.points[a]); }
    bool is_flat(Exact3 out, std::uint32_t a, std::uint32_t b, std::uint32_t c) const;
    std::size_t find_edges(std::uint32_t point);
    bool is_smooth(std::span<Use> edge) const;
    Choice best(std::uint32_t point);
    bool partners(std::span<const Use> edge, bool any);
    bool alike(std::uint32_t a, std::uint32_t b) const;
    bool is_left_alone(std::uint32_t across, std::uint32_t point, std::uint32_t onto);
    bool may(std::uint32_t point, std::uint32_t onto);
    double in_the_air(std::uint32_t point, std::uint32_t onto, double enough) const;
    double shaded_wrong(std::uint32_t point, std::uint32_t onto, double enough) const;
    double missed(std::uint32_t point, std::uint32_t onto, double& looks) const;
    double extra_lost(std::uint32_t own, const std::array<std::uint32_t, 3>& there, const std::array<double, 3>& shares, double area) const;
    double skin_apart(std::uint32_t a, std::uint32_t b) const;
    void wish(std::uint32_t point);
    void move(std::uint32_t point, std::uint32_t onto);
    void drop_piece(std::uint32_t piece);

    std::uint32_t point_of(std::uint32_t corner) const { return all_.point_of[corner]; }
    std::uint32_t& next_of(std::uint32_t slot) { return triangles_[slot / 3].next[slot % 3]; }
    template <typename Each>
    bool each_at(std::uint32_t point, const Each& each);

    std::span<const Shape* const> shapes_;
    const JoinedShapes& all_;
    const CollapseLimits& limits_;
    const double most_;                              // that a step may cost
    Collapses done_;
    std::vector<Triangle> triangles_;                // as they are now
    std::vector<std::uint32_t> first_slot_;          // of each point the chain of its triangles
    std::vector<Look> looks_;                        // of each corner
    std::vector<LookExtra> extra_;                   // of each corner, or none
    std::vector<std::uint32_t> shape_of_;            // of each corner
    std::vector<SkinCorner> skin_;                   // of each corner, or none
    std::vector<double> missed_looks_;               // of each corner: what those before it that it stands for have lost
    std::vector<Quadric> quadrics_;                  // of each point
    std::vector<std::uint32_t> numbers_;             // of each point: only its last wish counts. 0: it has none
    std::vector<std::uint8_t> point_gone_;
    std::vector<std::uint32_t> triangles_of_piece_, first_of_piece_, by_piece_;  // the last has the triangles of each piece, one piece after another
    std::priority_queue<Wish> wishes_;
    std::size_t left_ = 0;

    std::vector<std::uint64_t> mark_;                // of each point, to see quickly whether it is among some
    std::uint64_t mark_now_ = 0;
    // Of the point that is looked at:
    std::vector<Ray> star_, other_star_;
    std::vector<Use> uses_;
    struct Edge {
        std::uint32_t first = 0, count = 0;  // of uses_
        bool smooth = false;
    };
    std::vector<Edge> edges_;
    std::vector<Partner> partners_;
    std::vector<std::uint32_t> around_;
};

}  // namespace engine
