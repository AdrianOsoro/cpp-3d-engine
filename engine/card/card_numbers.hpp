// Small things that CardPainter and CardRenderer both tell or take. Nothing of engine/voxel comes along.
#pragma once

#include <cstddef>
#include <cstdint>

namespace engine {

struct CardNumbers {
    std::size_t triangles = 0, sections = 0, commands = 0, calls = 0;  // of the last picture
    std::size_t shape_binds = 0;                                       // of buffers with corners and triangles of shapes, for the eye: few, however many shapes there are
    std::size_t things_seen_before = 0, things_begun_anew = 0;         // of the last picture's, while edges are smoothed over time
    std::size_t things_stiff = 0;                                      // of the last picture's: they were given bones and stand as they were modelled. The log says why
    std::size_t mesh_bytes = 0, reserved_bytes = 0;                    // on the card, for all meshes kept
    std::size_t depth_triangles = 0;                                   // drawn before those, for their depth alone
    std::size_t levels_chosen = 0;                                     // so many things were asked which of their levels the eye gets: those in the picture
    std::size_t bed_triangles = 0;                                     // of shapes, once more, for what lies behind water
    std::size_t shadow_maps = 0, shadow_triangles = 0;                 // drawn anew for the last picture
    std::size_t moving_shadow_maps = 0;                                // the same, for what moves
    std::size_t lamp_shadow_maps = 0;                                  // the same, for lamps: sheets with six fields each
    std::size_t shadow_bytes = 0;                                      // on the card, for all maps of this view
    std::size_t shape_bytes = 0, picture_bytes = 0;                    // on the card, for all shapes of triangles kept, and for all pictures on surfaces
};

enum class Clouds : std::uint8_t { at_once, little_by_little };

}  // namespace engine
