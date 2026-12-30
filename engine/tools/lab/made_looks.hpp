// Looks for the scenes of the lab, all worked out here: a picture of the colours and the relief that belongs to it. They repeat every kLookMetres.
#pragma once

#include "engine/view/relief.hpp"
#include "engine/view/texture.hpp"

namespace lab {

inline constexpr float kLookMetres = 2;

struct Look {
    engine::Image image;
    engine::Relief relief;
};
Look tiles();        // of a floor, dark and light, half a metre wide and worn
Look bricks();       // 25 by 12.5 cm, with joints of mortar
Look planks();       // 25 cm wide, along the picture
Look stones();       // blocks of pale stone, a metre by half a metre
Look roof_tiles();   // rows that lie over each other
Look cut_stone();    // the same stone in one piece, without joints
Look sheet();        // glass: white and quite level
Look plain();        // almost smooth: paint, plaster, metal

}  // namespace lab
