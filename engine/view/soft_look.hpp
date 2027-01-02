// What a body looks like that bends: a finely curved surface from the few points that a simulator moves. In between it is smoothed (Loop, "Smooth
// Subdivision Surfaces Based on Triangles", 1987), so that cloth in coarse cells still falls in round folds.
//
//   SoftLook look(skin, points, {.thick = 0.01F});
//   const ShapeHandle shape = painter.keep_shape(look.shape());
//   each picture:   look.follow(points);   painter.change_shape(shape, look.shape().corners);
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/view/shape.hpp"

namespace engine {

struct SoftLookRules {
    float thick = 0;   // metres. Of cloth, which is seen from both sides: then it gets a back and a rim. 0: it is closed, as jelly is
    float skin = 0;    // metres: so far outside the points it lies. As much as they keep from what they touch, or a gap is seen
    int finer = 1;     // each time every triangle becomes four
    std::vector<std::array<float, 2>> texture;  // the place on a picture for each point. None: all the same
};

class SoftLook {
public:
    // `skin`: three points for each triangle, anticlockwise as seen from outside. Throws std::invalid_argument if one is not there.
    SoftLook(std::span<const std::uint32_t> skin, std::span<const Vec3> points, SoftLookRules rules);

    void follow(std::span<const Vec3> points);  // as many as at the start
    const Shape& shape() const { return shape_; }

private:
    using Four [[gnu::vector_size(4 * sizeof(float))]] = float;  // x, y, z and nothing: they are added and multiplied in one go
    struct Mix {  // where a point of the finer surface lies: so much of each of these
        std::uint32_t first, count;
    };
    struct Part {
        std::uint32_t point;
        float share;
    };
    struct Level {
        std::vector<Mix> mixes;
        std::vector<Part> parts;
    };
    struct Triangle {  // of the finest surface, one side
        std::array<std::uint32_t, 3> points;
        float across, down;  // so much of its first and of its second side is the way in which the picture goes to the right
    };
    struct Ways {  // of a point: what the triangles round it look to, and where their picture goes to the right
        Four out, along;
    };
    static Four four(Vec3 v) { return Four{v.x, v.y, v.z, 0}; }
    static Vec3 three(const Four& v) { return {v[0], v[1], v[2]}; }
    static void mix_points(const Level& level, const std::vector<Four>& from, std::vector<Four>& to);
    std::vector<std::uint32_t> refine(std::span<const std::uint32_t> triangles, std::vector<Four>& rest);  // `rest`: gets the finer ones

    SoftLookRules rules_;
    std::vector<Level> levels_;
    std::vector<std::uint32_t> used_;       // points of the skin, among all
    std::vector<Triangle> triangles_;
    std::vector<Four> at_, next_;
    std::vector<Ways> ways_;
    Shape shape_;
};

}  // namespace engine
