#include "metro/looks.hpp"

namespace metro {

CityLooks looks_of(World& w, Character character, Climate climate) {
    CityLooks c;
    c.character = character;
    c.asphalt = w.mix({{"gray_concrete", 30}, {"cyan_terracotta", 1}});
    c.pavement = w.mix({{"smooth_stone", 6}, {"light_gray_concrete", 1}, {"andesite", 1}});
    c.lawn = climate == Climate::dry ? w.mix({{"grass_block[snowy=false]", 5}, {"coarse_dirt", 1}}) : w.mix({{"grass_block[snowy=false]", 14}, {"moss_block", 1}});
    using enum Facade;
    switch (character) {
        case Character::brick: {
            c.trim = "stone_brick";
            c.pavement = w.mix({{"stone_bricks", 3}, {"andesite", 2}, {"polished_andesite", 1}});
            const Mix red = w.mix({{"bricks", 7}, {"granite", 1}}), brown = w.mix({{"mud_bricks", 6}, {"packed_mud", 1}}), dark = w.mix({{"deepslate_bricks", 5}, {"deepslate_tiles", 2}}),
                      grey = w.mix({{"stone_bricks", 6}, {"andesite", 1}}), rust = w.mix({{"brown_terracotta", 4}, {"brown_concrete", 1}});
            c.towers = {
                {red, "smooth_stone", "light_gray_stained_glass", "bricks", "polished_andesite", "stone_brick", "waxed_oxidized_cut_copper", "waxed_oxidized_copper", "iron_bars", "spruce_planks", deco, 5, {Crown::tiers, Crown::pyramid}},
                {grey, "polished_andesite", "gray_stained_glass", "stone_bricks", "deepslate_tiles", "stone_brick", "deepslate_tile", "deepslate_tiles", "iron_bars", "spruce_planks", deco, 6, {Crown::tiers, Crown::spire}},
                {dark, "polished_deepslate", "light_gray_stained_glass", "polished_deepslate", "deepslate_tiles", "polished_deepslate", "waxed_oxidized_cut_copper", "waxed_oxidized_copper", "iron_bars", "dark_oak_planks", punched, 5, {Crown::pyramid, Crown::tank}},
                {brown, "smooth_sandstone", "glass", "mud_bricks", "brown_terracotta", "smooth_sandstone", "waxed_weathered_cut_copper", "waxed_weathered_copper", "iron_bars", "spruce_planks", punched, 6, {Crown::tank, Crown::tiers}},
            };
            c.flats = {
                {red, "smooth_stone", "glass", "bricks", "bricks", "stone_brick", "brick", "bricks", "iron_bars", "spruce_planks", punched, 5, {Crown::tank, Crown::parapet}},
                {brown, "cut_sandstone", "glass", "mud_bricks", "mud_bricks", "smooth_sandstone", "brick", "bricks", "iron_bars", "oak_planks", punched, 4, {Crown::tank, Crown::parapet}},
                {rust, "polished_granite", "light_gray_stained_glass", "brown_terracotta", "granite", "polished_granite", "brick", "bricks", "iron_bars", "dark_oak_planks", deco, 5, {Crown::tank, Crown::parapet}},
                {dark, "polished_deepslate", "glass", "deepslate_bricks", "deepslate_tiles", "polished_andesite", "brick", "bricks", "iron_bars", "spruce_planks", punched, 5, {Crown::parapet, Crown::tank}},
            };
            c.houses = {
                {red, "bricks", "stone_bricks", "stone_brick", "deepslate_tile", "deepslate_tiles", "glass", "dark_oak", RoofKind::along},
                {red, "white_concrete", "bricks", "stone_brick", "brick", "bricks", "glass", "spruce", RoofKind::facing},
                {grey, "stone_bricks", "polished_andesite", "stone_brick", "deepslate_tile", "deepslate_tiles", "glass", "oak", RoofKind::facing},
                {brown, "mud_bricks", "cut_sandstone", "smooth_sandstone", "nether_brick", "nether_bricks", "glass", "dark_oak", RoofKind::along},
                {dark, "bricks", "polished_deepslate", "polished_deepslate", "deepslate_tile", "deepslate_tiles", "light_gray_stained_glass", "spruce", RoofKind::terrace},
            };
            c.civic = {
                {red, "stone_bricks", "stone_bricks", "smooth_stone", "glass", "stone_brick", "polished_granite", "white_terracotta", "dark_oak"},
                {grey, "polished_deepslate", "polished_andesite", "polished_andesite", "light_gray_stained_glass", "stone_brick", "spruce_planks", "light_gray_concrete", "spruce"},
                {brown, "stone_bricks", "cut_sandstone", "cut_sandstone", "glass", "smooth_sandstone", "oak_planks", "white_terracotta", "oak"},
            };
            break;
        }
        case Character::sandstone: {
            c.trim = "smooth_sandstone";
            c.pavement = w.mix({{"smooth_sandstone", 4}, {"cut_sandstone", 2}, {"smooth_stone", 1}});
            const Mix sand = w.mix({{"smooth_sandstone", 5}, {"sandstone", 1}}), white = w.mix({{"white_concrete", 5}, {"calcite", 1}}), clay = w.mix({{"terracotta", 4}, {"orange_terracotta", 1}}),
                      rose = w.mix({{"white_terracotta", 4}, {"smooth_sandstone", 1}}), red = w.mix({{"smooth_red_sandstone", 4}, {"red_sandstone", 1}});
            c.towers = {
                {sand, "chiseled_sandstone", "light_blue_stained_glass", "cut_sandstone", "smooth_sandstone", "smooth_sandstone", "waxed_cut_copper", "gold_block", "sandstone_wall", "birch_planks", arches, 6, {Crown::dome, Crown::pyramid}},
                {white, "smooth_sandstone", "cyan_stained_glass", "smooth_sandstone", "light_blue_terracotta", "smooth_sandstone", "prismarine_brick", "prismarine_bricks", "glass_pane", "birch_planks", ribbon, 6, {Crown::screen, Crown::spire}},
                {rose, "cut_sandstone", "brown_stained_glass", "smooth_sandstone", "terracotta", "sandstone", "waxed_cut_copper", "dark_prismarine", "sandstone_wall", "birch_planks", arches, 5, {Crown::dome, Crown::garden}},
                {sand, "smooth_quartz", "blue_stained_glass", "smooth_quartz", "cut_sandstone", "smooth_quartz", "prismarine_brick", "prismarine_bricks", "glass_pane", "birch_planks", frame, 5, {Crown::spire, Crown::helipad}},
            };
            c.flats = {
                {sand, "cut_sandstone", "light_blue_stained_glass", "cut_sandstone", "smooth_sandstone", "smooth_sandstone", "sandstone", "smooth_sandstone", "sandstone_wall", "birch_planks", arches, 5, {Crown::parapet, Crown::garden}},
                {white, "smooth_sandstone", "glass", "white_concrete", "light_blue_terracotta", "smooth_sandstone", "sandstone", "smooth_sandstone", "birch_fence", "birch_planks", arches, 6, {Crown::garden, Crown::parapet}},
                {clay, "cut_red_sandstone", "glass", "terracotta", "red_terracotta", "smooth_red_sandstone", "sandstone", "terracotta", "acacia_fence", "acacia_planks", punched, 5, {Crown::parapet}},
                {rose, "smooth_sandstone", "light_blue_stained_glass", "white_terracotta", "pink_terracotta", "smooth_sandstone", "sandstone", "terracotta", "sandstone_wall", "birch_planks", ribbon, 5, {Crown::garden, Crown::parapet}},
            };
            c.houses = {
                {white, "white_concrete", "smooth_sandstone", "smooth_sandstone", "sandstone", "smooth_sandstone", "light_blue_stained_glass", "acacia", RoofKind::terrace, false, true},
                {sand, "smooth_sandstone", "cut_sandstone", "sandstone", "sandstone", "smooth_sandstone", "glass", "birch", RoofKind::terrace, false, true},
                {clay, "terracotta", "cut_red_sandstone", "smooth_red_sandstone", "red_sandstone", "red_sandstone", "glass", "acacia", RoofKind::terrace, true, true},
                {rose, "white_terracotta", "terracotta", "smooth_sandstone", "resin_brick", "resin_bricks", "glass", "jungle", RoofKind::along},
                {white, "calcite", "terracotta", "smooth_red_sandstone", "resin_brick", "resin_bricks", "light_blue_stained_glass", "acacia", RoofKind::facing},
            };
            c.civic = {
                {sand, "cut_sandstone", "cut_sandstone", "chiseled_sandstone", "light_blue_stained_glass", "smooth_sandstone", "polished_diorite", "white_terracotta", "birch"},
                {white, "smooth_sandstone", "smooth_sandstone", "cut_sandstone", "cyan_stained_glass", "smooth_sandstone", "polished_diorite", "white_concrete", "acacia"},
                {red, "cut_red_sandstone", "cut_sandstone", "cut_red_sandstone", "glass", "smooth_red_sandstone", "smooth_sandstone", "white_terracotta", "acacia"},
            };
            break;
        }
        case Character::garden: {
            c.trim = "smooth_quartz";
            c.pavement = w.mix({{"polished_diorite", 3}, {"smooth_stone", 3}, {"calcite", 1}});
            const Mix white = w.mix({{"white_concrete", 5}, {"smooth_quartz", 2}}), chalk = w.mix({{"calcite", 3}, {"white_concrete", 3}}), oak = w.mix({{"stripped_oak_wood[axis=y]", 5}, {"oak_planks", 1}}),
                      birch = w.mix({{"stripped_birch_wood[axis=y]", 5}, {"birch_planks", 1}}), moss = w.mix({{"green_terracotta", 3}, {"moss_block", 2}});
            c.towers = {
                {white, "stripped_oak_wood[axis=y]", "green_stained_glass", "stripped_oak_wood[axis=y]", "moss_block", "oak", "waxed_oxidized_cut_copper", "waxed_oxidized_copper", "glass_pane", "oak_planks", frame, 5, {Crown::garden, Crown::screen}, true},
                {chalk, "smooth_quartz", "lime_stained_glass", "smooth_quartz", "green_terracotta", "smooth_quartz", "waxed_oxidized_cut_copper", "waxed_oxidized_copper", "glass_pane", "birch_planks", ribbon, 5, {Crown::garden, Crown::spire}, true},
                {birch, "white_concrete", "glass", "stripped_birch_wood[axis=y]", "birch_planks", "birch", "waxed_oxidized_cut_copper", "waxed_oxidized_copper", "birch_fence", "birch_planks", curtain, 4, {Crown::screen, Crown::garden}, true},
                {moss, "smooth_quartz", "light_blue_stained_glass", "smooth_quartz", "moss_block", "smooth_quartz", "dark_prismarine", "dark_prismarine", "glass_pane", "oak_planks", punched, 5, {Crown::garden, Crown::pyramid}, true},
            };
            c.flats = {
                {white, "stripped_oak_wood[axis=y]", "glass", "stripped_oak_wood[axis=y]", "oak_planks", "oak", "oak", "oak_planks", "oak_fence", "oak_planks", ribbon, 5, {Crown::garden}, true},
                {oak, "white_concrete", "light_blue_stained_glass", "white_concrete", "stripped_oak_wood[axis=y]", "smooth_quartz", "oak", "oak_planks", "glass_pane", "oak_planks", frame, 5, {Crown::garden}, true},
                {chalk, "smooth_quartz", "green_stained_glass", "calcite", "moss_block", "smooth_quartz", "oak", "oak_planks", "birch_fence", "birch_planks", punched, 5, {Crown::garden, Crown::parapet}, true},
                {birch, "smooth_quartz", "glass", "smooth_quartz", "birch_planks", "birch", "oak", "oak_planks", "birch_fence", "birch_planks", ribbon, 6, {Crown::garden}, true},
            };
            c.houses = {
                {white, "stripped_oak_wood[axis=y]", "stripped_oak_wood[axis=y]", "oak", "dark_oak", "dark_oak_planks", "glass", "oak", RoofKind::facing},
                {birch, "white_concrete", "stripped_birch_wood[axis=y]", "birch", "waxed_oxidized_cut_copper", "waxed_oxidized_copper", "glass", "birch", RoofKind::along},
                {white, "white_concrete", "stripped_oak_wood[axis=y]", "smooth_quartz", "oak", "oak_planks", "light_blue_stained_glass", "oak", RoofKind::terrace, true},
                {chalk, "calcite", "stripped_spruce_wood[axis=y]", "spruce", "spruce", "spruce_planks", "glass", "spruce", RoofKind::facing},
                {oak, "oak_planks", "white_concrete", "smooth_quartz", "oak", "oak_planks", "green_stained_glass", "birch", RoofKind::terrace, true},
            };
            c.civic = {
                {white, "polished_diorite", "stripped_oak_wood[axis=y]", "stripped_oak_wood[axis=y]", "green_stained_glass", "smooth_quartz", "oak_planks", "white_concrete", "oak"},
                {chalk, "smooth_stone", "smooth_quartz", "smooth_quartz", "glass", "smooth_quartz", "birch_planks", "white_concrete", "birch"},
                {birch, "smooth_quartz", "smooth_quartz", "white_concrete", "light_blue_stained_glass", "birch", "birch_planks", "white_concrete", "birch"},
            };
            break;
        }
        default: {
            c.trim = "smooth_quartz";
            const Mix pale(w.id("light_gray_concrete")), dark(w.id("gray_concrete")), quartz(w.id("smooth_quartz")), white(w.id("white_concrete")), black(w.id("black_concrete"));
            c.towers = {
                {pale, "white_concrete", "light_blue_stained_glass", "white_concrete", "blue_stained_glass", "smooth_quartz", "smooth_quartz", "smooth_quartz", "glass_pane", "birch_planks", curtain, 5, {Crown::spire, Crown::screen}},
                {black, "black_concrete", "gray_stained_glass", "polished_deepslate", "black_stained_glass", "polished_deepslate", "polished_deepslate", "polished_deepslate", "glass_pane", "dark_oak_planks", curtain, 4, {Crown::screen, Crown::helipad}},
                {quartz, "smooth_quartz", "blue_stained_glass", "smooth_quartz", "light_blue_stained_glass", "smooth_quartz", "smooth_quartz", "smooth_quartz", "glass_pane", "birch_planks", frame, 6, {Crown::helipad, Crown::spire}},
                {dark, "light_gray_concrete", "cyan_stained_glass", "iron_block", "cyan_terracotta", "andesite", "waxed_oxidized_cut_copper", "waxed_oxidized_copper", "glass_pane", "spruce_planks", ribbon, 5, {Crown::screen, Crown::pyramid}},
            };
            c.flats = {
                {white, "light_gray_concrete", "light_blue_stained_glass", "white_concrete", "gray_concrete", "smooth_quartz", "smooth_quartz", "smooth_quartz", "glass_pane", "birch_planks", frame, 5, {Crown::parapet, Crown::garden}},
                {dark, "white_concrete", "gray_stained_glass", "gray_concrete", "black_concrete", "andesite", "smooth_quartz", "smooth_quartz", "glass_pane", "spruce_planks", ribbon, 6, {Crown::parapet, Crown::screen}},
                {white, "white_concrete", "blue_stained_glass", "yellow_concrete", "yellow_concrete", "smooth_quartz", "smooth_quartz", "smooth_quartz", "glass_pane", "oak_planks", punched, 5, {Crown::parapet}},
                {pale, "gray_concrete", "cyan_stained_glass", "light_gray_concrete", "orange_terracotta", "andesite", "smooth_quartz", "smooth_quartz", "iron_bars", "birch_planks", punched, 4, {Crown::garden, Crown::parapet}},
            };
            c.houses = {
                {white, "stripped_spruce_wood[axis=y]", "gray_concrete", "smooth_quartz", "smooth_quartz", "smooth_quartz", "light_blue_stained_glass", "spruce", RoofKind::terrace},
                {dark, "white_concrete", "white_concrete", "andesite", "andesite", "andesite", "light_blue_stained_glass", "dark_oak", RoofKind::terrace, true},
                {white, "white_concrete", "light_gray_concrete", "andesite", "deepslate_tile", "deepslate_tiles", "glass", "spruce", RoofKind::facing},
                {pale, "light_gray_concrete", "stripped_oak_wood[axis=y]", "oak", "polished_deepslate", "polished_deepslate", "gray_stained_glass", "oak", RoofKind::along},
            };
            c.civic = {
                {white, "polished_andesite", "light_gray_concrete", "light_gray_concrete", "light_blue_stained_glass", "smooth_quartz", "polished_andesite", "white_concrete", "birch"},
                {pale, "gray_concrete", "white_concrete", "white_concrete", "cyan_stained_glass", "smooth_quartz", "polished_diorite", "white_concrete", "spruce"},
                {quartz, "polished_andesite", "gray_concrete", "gray_concrete", "blue_stained_glass", "smooth_quartz", "birch_planks", "white_concrete", "birch"},
            };
        }
    }
    return c;
}

}  // namespace metro
