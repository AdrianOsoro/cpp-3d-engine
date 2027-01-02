// What belongs to one view of the world: its size, its pictures on the card, what the picture before has left for the next one, its shadows, and what is
// placed in it. The passes take it beside CardParts, which holds what all views have in common.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "engine/card/card_eye.hpp"
#include "engine/card/enlarger.hpp"
#include "engine/card/glow.hpp"
#include "engine/card/lamps.hpp"
#include "engine/card/models.hpp"
#include "engine/card/occlusion.hpp"
#include "engine/card/overlay.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/card/puffs.hpp"
#include "engine/card/shadows.hpp"
#include "engine/card/shapes.hpp"
#include "engine/card/time_smoother.hpp"
#include "engine/card/water.hpp"
#include "engine/render/panes.hpp"

namespace engine {

struct CardView {
    using Command = CardParts::Command;

    explicit CardView(CardParts& parts);  // without a size: see CardParts::resize()

    int width = 0, height = 0;
    PictureSize scene;  // smaller than the picture, or the same
    double share = 1;
    std::array<float, 2> shift{};  // of the scene, in its pixels: to the right and down
    Enlarge how = Enlarge::fsr1;
    std::unique_ptr<Enlarger> enlarger;  // made when first needed, and used only while there is a `small` picture
    Enlarge made_for = Enlarge::fsr1;

    CardTexture edges, light, depth, small, picture;  // `edges` holds the samples; without them light is drawn at once
    CardTexture moved;                                // see moved.glsl. Only for smoothing over time
    bool drawn = false;                               // at this size
    std::uint64_t frame = 0;    // in which it was last drawn, see CardParts::frame_number
    std::uint64_t changes = 0;  // as CardParts::changes, of this view alone

    std::unique_ptr<TimeSmoother> smoother;  // while edges are smoothed over time
    std::unique_ptr<Occlusion> occlusion;    // only if wanted
    Glow glow;
    bool glows = false;  // wanted, that is; without its pictures there is none
    CardEye eye;
    bool mirrors = false;      // wanted
    std::size_t mirrored = 0;  // pictures
    std::size_t turned = 0;    // the same
    float next_turn() {        // above 0 and up to 1, and spread evenly however many follow one another
        turned = turned % 64 + 1;
        return 1.0F - static_cast<float>(std::fmod(static_cast<double>(turned) * 0.6180339887, 1.0));
    }
    Shadows shadows;
    Lamps lamps;
    ModelsInView models;
    ShapesInView shapes;
    WatersInView waters;
    Puffs puffs;
    Overlay* overlay = nullptr;

    CardBuffer places, commands, thens;
    std::size_t place_room = 0, command_room = 0, then_room = 0;
    CardTransfer lists;  // places, commands and thens on their way
    std::uint32_t lists_room = 0;

    std::vector<FlatBox> flat;
    bool flat_changed = false;
    CardBuffer flat_buffer;
    std::size_t flat_room = 0;
    std::optional<BoxEdges> framed;

    std::vector<DebugLine> debug_list;      // as the game gave them
    std::vector<CardParts::LineEnd> line_ends;  // two for each line, made anew for each picture because the eye moves
    std::size_t hidden_ends = 0;            // so many of them, the first ones, hide behind walls
    CardBuffer line_buffer;
    CardTransfer line_way;      // to line_buffer, and as long. Kept: a new one for each picture took 0.4 ms with 19,000 lines
    std::size_t line_room = 0;  // ends

    // Kept from picture to picture, so that no memory is asked for in each.
    std::vector<std::vector<Command>> solid_commands, cut_out_commands;  // for each block
    std::vector<std::vector<Command>> thing_solid_commands, thing_cut_out_commands;  // the same for what moves, while edges are smoothed over time
    std::vector<Command> glass_commands;
    PaneOrder panes;  // glass and water of all kinds
    std::vector<Pane> panes_here;  // of one section
    std::vector<CardParts::PlaceOfSection> section_places;  // one for each item, and then one more for each thing that moves
    std::vector<CardParts::PlaceOfSection> thing_places;    // the latter
    std::vector<Placement> old_places;                  // for each of the latter, see thing.vert
    std::vector<CardParts::SeenThing> seen_now, seen_before;  // the second by key(), of the last picture that was drawn
    CardNumbers numbers;  // without those of the meshes
};

}  // namespace engine
