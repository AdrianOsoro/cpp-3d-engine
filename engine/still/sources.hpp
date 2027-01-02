// All that shines beside the sun and the sky: lamps, which are balls, and triangles that glow. There may be thousands, and a point asks one of them for each path:
// more often one that is bright and near. They lie in a tree, and the way down says how likely each is (A. Conty and C. Kulla, "Importance Sampling of Many
// Lights with Adaptive Tree Splitting", 2018, without the splitting).
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine::still {

struct Ball {  // places count from the eye
    Vec3 at;
    float radius = 0.1F;
    Vec3 light;       // that it sends from each point of itself in every direction
    float reach = 0;  // above 0: it ends there, as the card has it. 0: as in nature
};
struct Glowing {  // a triangle: it shines to the side from which its corners go round anticlockwise
    std::array<Vec3, 3> corner;
    Vec3 light;  // about, for how often it is asked
    std::uint32_t which = 0;  // as whoever adds it names it
    bool both_sides = false;
};

class Sources {
public:
    static constexpr std::uint32_t kNone = UINT32_MAX;

    void clear();
    void add(const Ball& ball);
    void add(const Glowing& triangle);
    void finish();  // after the last one
    bool empty() const { return sources_.empty(); }
    std::size_t size() const { return sources_.size(); }

    struct Picked {
        std::uint32_t source = kNone;
        float chance = 0;
    };
    // `normal`: nothing behind it counts, unless it is {}.
    Picked pick(Vec3 from, Vec3 normal, float which) const;
    float chance_of(std::uint32_t source, Vec3 from, Vec3 normal) const;  // that pick() gives it

    // A way to one of them, and how likely that is, per part of a whole sphere.
    struct Towards {
        Vec3 way;
        float far = 0;      // to its surface
        float chance = 0;   // 0: there is none
        Vec3 light;         // of a ball. What a triangle sends depends on its picture
        std::array<float, 2> on{};  // where on the triangle: how much of its second and of its third corner
    };
    Towards towards(std::uint32_t source, Vec3 from, std::array<float, 2> where) const;
    // The chance of towards() for a way that has met it.
    float chance_towards(std::uint32_t source, Vec3 from, Vec3 way, float far) const;

    const Glowing* glowing(std::uint32_t source) const { return sources_[source].is_ball ? nullptr : &triangles_[sources_[source].number]; }
    Vec3 light_of_ball(std::uint32_t source, Vec3 from) const;

    // Calls met(source, far) for each ball that the way meets before `most`, in any order.
    template <typename Met>
    void balls_on(Vec3 from, Vec3 way, float most, Met met) const;

private:
    struct Source {
        bool is_ball = false;
        std::uint32_t number = 0;
        std::uint32_t leaf = 0;
    };
    struct Node {
        Vec3 low, high;
        float power = 0;
        std::uint32_t below = 0;   // the first of two; 0: it is a source itself
        std::uint32_t source = 0, above = 0;
        bool has_balls = false;
    };
    void split(std::uint32_t node, std::span<std::uint32_t> own);
    Node node_of(std::uint32_t source) const;
    static float weight(const Node& node, Vec3 from, Vec3 normal);
    static bool meets(const Node& node, Vec3 from, Vec3 way, float most);
    static bool meets(const Ball& ball, Vec3 from, Vec3 way, float most, float& far);

    std::vector<Source> sources_;
    std::vector<Ball> balls_;
    std::vector<Glowing> triangles_;
    std::vector<Node> nodes_;
    bool has_balls_ = false;
};

template <typename Met>
void Sources::balls_on(Vec3 from, Vec3 way, float most, Met met) const {
    if (!has_balls_) {
        return;
    }
    std::array<std::uint32_t, 64> waiting;
    std::size_t waits = 0;
    waiting[waits++] = 0;
    while (waits > 0) {
        const Node& node = nodes_[waiting[--waits]];
        if (!node.has_balls || !meets(node, from, way, most)) {
            continue;
        }
        if (node.below != 0) {
            waiting[waits++] = node.below, waiting[waits++] = node.below + 1;
        } else if (float far = 0; meets(balls_[sources_[node.source].number], from, way, most, far)) {
            met(node.source, far);
        }
    }
}

}  // namespace engine::still
