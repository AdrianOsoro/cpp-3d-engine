// What things and walls are covered with, all worked out instead of photographed: a picture of the colours and the relief that belongs to it.
// Shapes wear them as they are; for the faces of cells as_pattern() makes something of them that any colour can wear.
#pragma once

#include "engine/view/relief.hpp"
#include "engine/view/texture.hpp"

namespace engine {

inline constexpr float kCoveringMetres = 2;  // so wide and high is each, and then it begins again without a seam

struct Covering {
    Image image;
    Relief relief;
};
Covering make_tiles();       // of a floor, dark and light, half a metre wide and worn
Covering make_bricks();      // 25 by 12.5 cm, with joints of mortar
Covering make_planks();      // 25 cm wide, along the picture
Covering make_timber();      // one piece of sawn wood with knots, its grain along the picture
Covering make_stones();      // blocks of pale stone, a metre by half a metre
Covering make_cut_stone();   // the same stone in one piece, without joints
Covering make_roof_tiles();  // rows that lie over each other
Covering make_concrete();    // as it comes out of its boards: a joint every metre, holes of the ties, small bubbles
Covering make_plaster();     // rubbed on by hand, never quite even
Covering make_weave();       // pale cloth: threads over and under each other. For a true size it lies as four pictures on two metres
Covering make_checked();     // the same with checks in red
Covering make_plain();       // almost smooth: paint, metal
Covering make_level();       // white and quite level: glass

// Adds it as kPatternMetres of a surface, and in shades around half the light, so that a material keeps its own colour under it.
void add_as_pattern(Patterns& to, const Covering& covering);
// The same for a picture that is a pattern already, such as from make_grain().
void add_level(Patterns& to, Image image);

}  // namespace engine
