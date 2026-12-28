// The furniture itself, built from vanilla blocks. Every function returns one piece in its own coordinates: a along the
// wall it stands against, b away from it, h above the floor.
#pragma once

#include "interior/fitter.hpp"

namespace interior {

// Living rooms
Piece sofa(int seats, bool table);
Piece corner_sofa(int seats, int side);
Piece screen_and_sofa(int seats, int away);  // a television with a sofa facing it from `away` blocks
Piece television(int wide);
Piece armchair_and_lamp();
Piece bookcase(int wide, int high);
Piece low_shelf(int wide);
Piece fireplace(bool lit);
Piece upright_piano();
Piece grand_piano();
Piece aquarium(int wide);
Piece floor_lamp(bool old);
Piece plant(int kind);
Piece big_plant();
Piece rug(int wide, int deep, bool border);

// Eating and cooking
Piece dining_table(int length, bool dressed, bool old);
Piece small_table();                          // two seats at a wall
Piece kitchen_row(int length, bool old, bool rich);
Piece kitchen_island(int length);
Piece fridge();
Piece hearth(int wide);
Piece round_table(bool old);

// Sleeping
Piece double_bed(bool tables, bool rich);
Piece single_bed(bool table);
Piece bunk_bed();
Piece cot();
Piece wardrobe(int wide);
Piece chest_of_drawers(int wide);
Piece toys(int kind);

// Washing
Piece shower(bool rich);
Piece bathtub();
Piece toilet();
Piece basin(int wide, bool rich);
Piece washing_machine();
Piece towels();
Piece coats(int wide);

// Work
Piece desk(int wide, bool screen);
Piece desk_block(int pairs);                  // desks face to face, with chairs on both sides
Piece meeting_table(int length, bool two_wide);
Piece wall_screen(int wide);
Piece boss_desk();
Piece server_rack(int wide);
Piece reception_desk(int wide);
Piece copier();
Piece water_cooler();
Piece pigeonholes(int wide);

// Keeping fit
Piece treadmill();
Piece weights();
Piece punchbag(int tall);
Piece mat();

// Old trades and stores
Piece barrels(int wide, int high);
Piece crates(int wide, int kind);
Piece forge();
Piece anvil_stand();
Piece work_bench(int wide, int trade);
Piece loom_and_wool();
Piece oven();
Piece counter_with_goods(int wide, int trade);
Piece shelf_of(int wide, int trade);
Piece brewing_table();
Piece firewood(int wide);
Piece tavern_table();
Piece tool_wall(int wide);

}  // namespace interior
