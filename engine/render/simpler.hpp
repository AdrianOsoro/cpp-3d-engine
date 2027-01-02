// A shape with fewer triangles that looks the same from far away.
//
//   const std::vector<SimplerShape> levels = simpler_levels(shape);        // once, while loading
//   ... levels[i] will do from levels[i].error * pixels_for_one_radian metres on: there it is off by one pixel
//
// Corners are only left out, never moved or mixed, so each that stays has all it had; seams, hard edges, borders and what touches there stay closed. Pieces
// that hang on nothing, such as bolts, go altogether once they are no larger than the error. Everything comes out the same on every computer and with any number of threads.
// All of it throws std::invalid_argument if a shape does not fit (must_fit). What is odd but fits is taken as it is: triangles that are lines or points, corners
// given twice, edges of many triangles. A million triangles take some ten seconds; only a fan of very many long thin ones round one corner takes longer, with the square of
// how many they are: 20,000 a second.
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "engine/view/shape.hpp"

namespace engine {

class Jobs;

struct SimplerRules {
    std::size_t triangles = 0;                                // no more than these, if it can be had; 0: as few as `error` allows
    float error = std::numeric_limits<float>::infinity();     // metres, and never more than this
    bool borders_stay = false;                                // where another shape touches that is made simpler by itself, or not at all: every corner of an open border stays
    // How much light that falls wrongly counts beside a surface that lies wrongly. 0: only at each corner that goes, which will do for what is dull. About 1.5 for what mirrors, such as the paint of
    // a car: else light runs in streaks along the gaps round its doors. A level of the same size is then farther off.
    float shine = 0;
    std::span<const float> shines{};  // of a thing of several shapes, each its own in place of `shine`: one for each shape, or none. See shine_of() in render/levels_of_detail.hpp
};
struct SimplerShape {
    Shape shape;
    std::vector<std::uint32_t> from;  // which corner of the old shape each one was
    // Metres: so far is the worst place of the old surface from the new one, or of the new from the old, or so large is a piece that was left out. Measured at every corner of the
    // old one, and at the middle and the three edges of every new triangle; what lies between can be off by a little more. Of a shape with bones as it was modelled.
    float error = 0;
    // Metres, and no less than `error`: the same with normals, pictures and light that lie wrongly counted as so many metres. This is for the eye; a shadow has only the shape.
    float seen = 0;
};
SimplerShape simpler(const Shape& shape, const SimplerRules& rules, Jobs* jobs = nullptr);

// Level 1, 2 and so on, each of about half the triangles of the one before, for as long as that pays; none if it never does. The error never gets less from one to the next.
// `rules` says where to end.
std::vector<SimplerShape> simpler_levels(const Shape& shape, const SimplerRules& rules = {}, Jobs* jobs = nullptr);

// The same for a thing of several shapes, such as a car whose paint and chrome are two: where they touch they stay together. Each level has as many shapes as were given; some may have nothing left.
struct SimplerThing {
    std::vector<SimplerShape> shapes;  // all with the error of the whole
    std::size_t triangles = 0;
    float error = 0, seen = 0;
};
SimplerThing simpler(std::span<const Shape* const> shapes, const SimplerRules& rules, Jobs* jobs = nullptr);
std::vector<SimplerThing> simpler_levels(std::span<const Shape* const> shapes, const SimplerRules& rules = {}, Jobs* jobs = nullptr);

}  // namespace engine
