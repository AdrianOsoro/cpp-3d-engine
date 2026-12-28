#include "building/style.hpp"

#include <algorithm>
#include <string_view>

namespace {

struct RoofKit {
    Mix mix;
    std::string stairs, slab, trim_stairs, trim_slab;
};

RoofKit roof_of(World& w, std::string_view kind) {
    if (kind == "slate") {
        return {w.mix({{"deepslate_tiles", 7}, {"cracked_deepslate_tiles", 1}, {"deepslate_bricks", 1}}), "deepslate_tile_stairs", "deepslate_tile_slab", "polished_andesite_stairs", "polished_andesite_slab"};
    }
    if (kind == "tile") {
        return {w.mix({{"bricks", 5}, {"granite", 1}}), "brick_stairs", "brick_slab", "spruce_stairs", "spruce_slab"};
    }
    if (kind == "copper") {
        return {w.mix({{"oxidized_cut_copper", 3}, {"waxed_weathered_cut_copper", 1}}), "oxidized_cut_copper_stairs", "oxidized_cut_copper_slab", "smooth_quartz_stairs", "smooth_quartz_slab"};
    }
    if (kind == "blue") {
        return {w.mix({{"dark_prismarine", 1}}), "dark_prismarine_stairs", "dark_prismarine_slab", "birch_stairs", "birch_slab"};
    }
    if (kind == "red") {
        return {w.mix({{"red_nether_bricks", 1}}), "red_nether_brick_stairs", "red_nether_brick_slab", "dark_oak_stairs", "dark_oak_slab"};
    }
    if (kind == "dark") {
        return {w.mix({{"dark_oak_planks", 1}}), "dark_oak_stairs", "dark_oak_slab", "stripped_spruce", "spruce_slab"};
    }
    if (kind == "mud") {
        return {w.mix({{"mud_bricks", 3}, {"packed_mud", 1}}), "mud_brick_stairs", "mud_brick_slab", "spruce_stairs", "spruce_slab"};
    }
    if (kind == "moss") {
        return {w.mix({{"mossy_cobblestone", 3}, {"cobblestone", 2}}), "mossy_cobblestone_stairs", "mossy_cobblestone_slab", "dark_oak_stairs", "dark_oak_slab"};
    }
    if (kind == "tuff") {
        return {w.mix({{"tuff_bricks", 4}, {"polished_tuff", 1}}), "tuff_brick_stairs", "tuff_brick_slab", "dark_oak_stairs", "dark_oak_slab"};
    }
    return {w.mix({{"spruce_planks", 1}}), "spruce_stairs", "spruce_slab", "dark_oak_stairs", "dark_oak_slab"};
}

Materials make(World& w, Mix base, std::string_view base_family, Mix wall, std::string_view post, std::string_view trim,
               std::string_view wood, std::string_view roof, std::string_view glass = "glass_pane") {
    Materials m;
    m.base = std::move(base);
    m.wall = std::move(wall);
    const std::string family(base_family);
    m.base_stairs = family + "_stairs";
    m.base_slab = family + "_slab";
    m.base_wall = family + "_wall";
    m.post = post;
    m.trim_stairs = std::string(trim) + "_stairs";
    m.trim_slab = std::string(trim) + "_slab";
    m.wood = wood;
    m.planks = std::string(wood) + "_planks";
    const RoofKit kit = roof_of(w, roof);
    m.roof = kit.mix;
    m.roof_stairs = kit.stairs;
    m.roof_slab = kit.slab;
    m.roof_trim_stairs = kit.trim_stairs == "stripped_spruce" ? "spruce_stairs" : kit.trim_stairs;
    m.roof_trim_slab = kit.trim_slab;
    m.glass = glass;
    return m;
}

}  // namespace

std::vector<Style> styles_for(World& w, District district, int width, int depth) {
    const Mix cobble = w.mix({{"cobblestone", 5}, {"stone", 1}, {"andesite", 2}, {"mossy_cobblestone", 1}});
    const Mix stone_brick = w.mix({{"stone_bricks", 7}, {"cracked_stone_bricks", 1}, {"andesite", 1}, {"stone", 1}});
    const Mix plaster = w.mix({{"white_terracotta", 4}, {"calcite", 2}, {"mushroom_stem", 1}});
    const Mix cream = w.mix({{"smooth_sandstone", 3}, {"end_stone_bricks", 1}, {"birch_planks", 1}});
    const Mix ochre = w.mix({{"yellow_terracotta", 3}, {"orange_terracotta", 1}, {"stripped_oak_wood", 1}});
    const Mix rose = w.mix({{"pink_terracotta", 2}, {"white_terracotta", 1}, {"terracotta", 1}});
    const Mix pale_blue = w.mix({{"light_blue_terracotta", 1}, {"light_gray_wool", 1}, {"diorite", 1}});
    const Mix brick = w.mix({{"bricks", 6}, {"granite", 1}, {"terracotta", 1}});
    const Mix mud = w.mix({{"mud_bricks", 4}, {"packed_mud", 2}, {"brown_terracotta", 1}});
    const Mix patched = w.mix({{"spruce_planks", 3}, {"oak_planks", 2}, {"dark_oak_planks", 1}, {"mud_bricks", 1}, {"stripped_spruce_wood", 1}});
    const Mix smooth = w.mix({{"smooth_stone", 3}, {"polished_andesite", 2}, {"stone", 2}});
    const Mix pale = w.mix({{"calcite", 4}, {"polished_diorite", 2}, {"diorite", 1}, {"smooth_quartz", 1}});
    const Mix tarred = w.mix({{"spruce_planks", 4}, {"stripped_spruce_wood", 1}, {"dark_oak_planks", 1}});
    const Mix barn = w.mix({{"stripped_dark_oak_wood", 1}, {"dark_oak_planks", 2}, {"spruce_planks", 1}});
    const Mix tuff = w.mix({{"tuff_bricks", 5}, {"polished_tuff", 2}, {"tuff", 1}});

    const Mix rose_stone = w.mix({{"polished_granite", 2}, {"granite", 1}, {"white_terracotta", 3}});
    const Mix grey_boards = w.mix({{"stripped_dark_oak_wood", 1}, {"dark_oak_planks", 2}, {"tuff", 1}, {"spruce_planks", 1}});
    const Mix daub = w.mix({{"white_terracotta", 2}, {"packed_mud", 1}, {"light_gray_terracotta", 2}, {"mushroom_stem", 1}});
    const Mix red_boards = w.mix({{"mangrove_planks", 4}, {"stripped_mangrove_wood", 1}});

    const bool large = std::min(width, depth) >= 12;
    std::vector<Style> out;
    const auto add = [&](Style style) { out.push_back(std::move(style)); };
    switch (district) {
        case District::market:
            add({.trade = Trade::townhouse, .materials = make(w, cobble, "cobblestone", plaster, "dark_oak_log", "dark_oak", "oak", "tile"), .min_floors = 2, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.4, .flowers = 0.7, .balconies = 0.1, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            add({.trade = Trade::merchant, .materials = make(w, stone_brick, "stone_brick", ochre, "spruce_log", "spruce", "spruce", "slate"), .min_floors = 3, .max_floors = 4, .jetty = true, .timber = true, .shutters = 0.6, .flowers = 0.6, .balconies = 0.2, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            add({.trade = Trade::townhouse, .materials = make(w, stone_brick, "stone_brick", rose, "stripped_dark_oak_log", "dark_oak", "dark_oak", "blue"), .min_floors = 2, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.5, .flowers = 0.8, .balconies = 0.2, .roofs = {Roof::gable, Roof::hip}, .pitch = Pitch::normal});
            add({.trade = Trade::merchant, .materials = make(w, brick, "brick", cream, "oak_log", "oak", "birch", "red"), .min_floors = 3, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.7, .flowers = 0.5, .balconies = 0.25, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            if (large) {
                add({.trade = Trade::tavern, .materials = make(w, cobble, "cobblestone", plaster, "spruce_log", "spruce", "spruce", "dark"), .min_floors = 2, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.6, .flowers = 0.6, .balconies = 0.3, .roofs = {Roof::gable}, .pitch = Pitch::normal});
            }
            break;
        case District::nobles:
            add({.trade = Trade::mansion, .materials = make(w, smooth, "stone_brick", brick, "polished_andesite", "smooth_quartz", "birch", "copper"), .min_floors = 2, .max_floors = 3, .ground_height = 5, .upper_height = 5, .shutters = 0.3, .flowers = 0.6, .balconies = 0.35, .roofs = {Roof::hip, Roof::mansard}, .pitch = Pitch::normal});
            add({.trade = Trade::mansion, .materials = make(w, stone_brick, "stone_brick", pale, "stripped_birch_log", "stone_brick", "birch", "slate"), .min_floors = 2, .max_floors = 3, .ground_height = 5, .upper_height = 4, .shutters = 0.5, .flowers = 0.7, .balconies = 0.3, .roofs = {Roof::mansard, Roof::hip}, .pitch = Pitch::steep});
            add({.trade = Trade::mansion, .materials = make(w, tuff, "tuff_brick", cream, "polished_tuff", "sandstone", "dark_oak", "blue"), .min_floors = 2, .max_floors = 3, .shutters = 0.4, .flowers = 0.6, .balconies = 0.3, .roofs = {Roof::gable, Roof::hip}, .pitch = Pitch::steep});
            add({.trade = Trade::mansion, .materials = make(w, stone_brick, "stone_brick", rose_stone, "polished_diorite", "smooth_quartz", "dark_oak", "tuff"), .min_floors = 2, .max_floors = 3, .ground_height = 5, .shutters = 0.6, .flowers = 0.7, .balconies = 0.25, .roofs = {Roof::hip, Roof::gable}, .pitch = Pitch::steep});
            break;
        case District::cathedral:
            add({.trade = Trade::chapterhouse, .materials = make(w, stone_brick, "stone_brick", pale, "stone_bricks", "polished_diorite", "birch", "slate"), .min_floors = 2, .max_floors = 3, .shutters = 0.1, .flowers = 0.4, .balconies = 0.05, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            add({.trade = Trade::chapterhouse, .materials = make(w, pale, "diorite", pale_blue, "stripped_birch_log", "quartz", "birch", "blue"), .min_floors = 2, .max_floors = 3, .shutters = 0.3, .flowers = 0.5, .balconies = 0.1, .roofs = {Roof::gable, Roof::hip}, .pitch = Pitch::steep});
            add({.trade = Trade::townhouse, .materials = make(w, stone_brick, "stone_brick", plaster, "stripped_spruce_log", "spruce", "spruce", "slate"), .min_floors = 2, .max_floors = 3, .timber = true, .shutters = 0.4, .flowers = 0.6, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            break;
        case District::crafts:
            add({.trade = Trade::workshop, .materials = make(w, cobble, "cobblestone", brick, "spruce_log", "spruce", "spruce", "slate"), .min_floors = 2, .max_floors = 2, .shutters = 0.4, .flowers = 0.15, .balconies = 0, .roofs = {Roof::gable}, .pitch = Pitch::normal});
            add({.trade = Trade::workshop, .materials = make(w, cobble, "cobblestone", tarred, "stripped_spruce_log", "cobblestone", "spruce", "tile"), .min_floors = 2, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.4, .flowers = 0.2, .balconies = 0, .roofs = {Roof::gable, Roof::hip}, .pitch = Pitch::normal});
            add({.trade = Trade::townhouse, .materials = make(w, brick, "brick", plaster, "spruce_log", "spruce", "oak", "wood"), .min_floors = 2, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.5, .flowers = 0.35, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            add({.trade = Trade::workshop, .materials = make(w, tuff, "tuff_brick", ochre, "dark_oak_log", "dark_oak", "dark_oak", "tuff"), .min_floors = 2, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.5, .flowers = 0.25, .balconies = 0.1, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            break;
        case District::slums:
            add({.trade = Trade::shack, .materials = make(w, mud, "mud_brick", patched, "spruce_log", "oak", "spruce", "wood", "brown_stained_glass_pane"), .min_floors = 1, .max_floors = 2, .ground_height = 4, .jetty = true, .crooked = true, .shutters = 0.5, .flowers = 0.1, .balconies = 0, .roofs = {Roof::gable}, .pitch = Pitch::normal});
            add({.trade = Trade::shack, .materials = make(w, cobble, "mossy_cobblestone", mud, "stripped_oak_log", "spruce", "oak", "mud", "gray_stained_glass_pane"), .min_floors = 1, .max_floors = 3, .ground_height = 4, .jetty = true, .crooked = true, .shutters = 0.4, .flowers = 0.1, .balconies = 0.05, .roofs = {Roof::gable}, .pitch = Pitch::shallow});
            add({.trade = Trade::shack, .materials = make(w, cobble, "mossy_cobblestone", grey_boards, "dark_oak_log", "dark_oak", "dark_oak", "moss", "brown_stained_glass_pane"), .min_floors = 2, .max_floors = 3, .ground_height = 4, .jetty = true, .crooked = true, .shutters = 0.6, .flowers = 0.1, .balconies = 0.1, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            add({.trade = Trade::shack, .materials = make(w, mud, "mud_brick", daub, "stripped_spruce_log", "spruce", "spruce", "tile", "gray_stained_glass_pane"), .min_floors = 1, .max_floors = 2, .ground_height = 4, .jetty = true, .timber = true, .crooked = true, .shutters = 0.4, .flowers = 0.15, .balconies = 0, .roofs = {Roof::gable}, .pitch = Pitch::normal});
            break;
        case District::docks:
            add({.trade = Trade::netloft, .materials = make(w, cobble, "cobblestone", tarred, "stripped_spruce_log", "dark_oak", "spruce", "wood"), .min_floors = 2, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.5, .flowers = 0.15, .balconies = 0.1, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            add({.trade = Trade::netloft, .materials = make(w, cobble, "cobblestone", pale_blue, "stripped_oak_log", "oak", "oak", "slate"), .min_floors = 2, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.6, .flowers = 0.3, .balconies = 0.1, .roofs = {Roof::gable}, .pitch = Pitch::steep});
            add({.trade = Trade::netloft, .materials = make(w, stone_brick, "stone_brick", red_boards, "stripped_birch_log", "birch", "spruce", "tuff"), .min_floors = 2, .max_floors = 3, .jetty = true, .timber = true, .shutters = 0.6, .flowers = 0.25, .balconies = 0.15, .roofs = {Roof::gable}, .pitch = Pitch::normal});
            if (large) {
                add({.trade = Trade::warehouse, .materials = make(w, cobble, "cobblestone", barn, "stripped_spruce_log", "spruce", "spruce", "slate"), .min_floors = 2, .max_floors = 3, .ground_height = 6, .upper_height = 5, .shutters = 0.5, .flowers = 0, .balconies = 0, .roofs = {Roof::gable}, .pitch = Pitch::normal});
                add({.trade = Trade::warehouse, .materials = make(w, stone_brick, "stone_brick", brick, "polished_andesite", "stone_brick", "dark_oak", "wood"), .min_floors = 2, .max_floors = 3, .ground_height = 6, .upper_height = 5, .shutters = 0.4, .flowers = 0, .balconies = 0, .roofs = {Roof::gable}, .pitch = Pitch::normal});
            }
            break;
        case District::castle:
            add({.trade = Trade::watchtower, .materials = make(w, stone_brick, "stone_brick", stone_brick, "deepslate_bricks", "deepslate_brick", "dark_oak", "slate"), .min_floors = 3, .max_floors = 4, .shutters = 0, .flowers = 0, .balconies = 0, .roofs = {Roof::hip}, .pitch = Pitch::steep});
            break;
    }
    return out;
}
