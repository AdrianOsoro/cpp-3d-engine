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
    static void mix_points(const Level& level, const std::vector<Vec3>& from, std::vector<Vec3>& to);
    std::vector<std::uint32_t> refine(std::span<const std::uint32_t> triangles, std::vector<Vec3>& rest);  // `rest`: gets the finer ones

    SoftLookRules rules_;
    std::vector<Level> levels_;
    std::vector<std::uint32_t> used_;       // points of the skin, among all
    std::vector<std::uint32_t> triangles_;  // of the finest surface, one side
    std::vector<Vec3> at_, next_, normal_, along_;
    Shape shape_;
};

}  // namespace engine
