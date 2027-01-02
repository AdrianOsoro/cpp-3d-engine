// What the street is made of. Each of these is one material of the renderer; looks.cpp says how it looks.
#pragma once

#include <cstddef>
#include <cstdint>

namespace street {

enum class Stuff : std::uint8_t {
    // the ground
    asphalt, tram_bed, bluestone, kerb, paving, cobbles, cobbles_red, cobbles_grey, ballast, lawn, earth, white_line, yellow_line, rail, groove, tactile,
    // Flinders Street Station
    render, render_plain, station_brick, base_stone, copper, copper_dark, green_iron, station_glass, stained_glass, clock_face, clock_hand, line_board, gilt, roof_tin, canopy_edge, hall_dark,
    // St Paul's
    sandstone, spire_stone, pale_stone, slate, church_glass,
    // Federation Square
    zinc, zinc_dark, square_stone, square_glass, green_glass,
    // the corner house and all other fronts
    pub_render, pub_tile, pub_sign, pub_green, front_cream, front_grey, front_white, front_brown, front_brick, front_concrete, front_dark, front_blue, front_rose, tower_glass, tower_blue, window, roof, white_paint, shop_dark, shop_goods, shop_glass,
    far_stone, far_brown, far_white, far_glass,
    // the bridge and the river's edge
    bridge_iron, bridge_red, bridge_stone,
    // what stands in the street
    steel, dark_steel, pole_concrete, wire, bin_green, lamp_glass, bark, leaves, leaves_pale, dead_leaves, cover_iron, stud_yellow, screen, sign_blue, sign_white, sign_red, sign_green, sign_yellow, hoarding, red_light, green_light, black,
    tram_white, tram_green, tram_yellow, tram_glass, tram_roof, head_light, board_letters, pigeon_grey, dirt,
    palette,  // all that are plain together, see palette.hpp
    count
};
inline constexpr std::size_t kStuffs = static_cast<std::size_t>(Stuff::count);

float metres_of(Stuff stuff);  // so wide and high is its picture on a surface

}  // namespace street
