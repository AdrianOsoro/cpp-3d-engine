#include "interior/taste.hpp"

#include <array>
#include <string_view>

#include "core/noise.hpp"

namespace interior {

void seal(Taste& taste) {
    taste.key = static_cast<std::uint64_t>(taste.manner) * 8 + static_cast<std::uint64_t>(taste.wealth);
    for (const std::string* word : {&taste.wood, &taste.dark, &taste.cloth, &taste.cloth2, &taste.counter, &taste.counter_block, &taste.partition, &taste.wet_floor, &taste.light, &taste.lamp, &taste.door}) {
        taste.key = stream_seed(taste.key, *word);
    }
}

Taste taste_for(Manner manner, Wealth wealth, std::uint64_t seed) {
    using Names = std::array<std::string_view, 4>;
    struct Range {
        Names wood, dark, cloth, cloth2, partition, wet_floor;
        std::array<std::string_view, 2> counter, counter_block, light, door;
    };
    static constexpr std::array<Range, kManners> kRanges{{
        {{"birch", "pale_oak", "birch", "oak"}, {"dark_oak", "spruce", "dark_oak", "warped"}, {"light_gray", "gray", "white", "cyan"}, {"red", "yellow", "light_blue", "orange"},
         {"white_concrete", "white_concrete", "light_gray_concrete", "calcite"}, {"smooth_quartz", "polished_diorite", "light_gray_concrete", "white_concrete"},
         {"quartz", "white_concrete"}, {"smooth_quartz", "white_concrete"}, {"end_rod[facing=down]", "lantern[hanging=true]"}, {"birch", "pale_oak"}},
        {{"birch", "birch", "pale_oak", "oak"}, {"birch", "oak", "spruce", "birch"}, {"white", "light_gray", "light_blue", "yellow"}, {"light_blue", "white", "lime", "gray"},
         {"white_concrete", "white_terracotta", "calcite", "white_concrete"}, {"polished_diorite", "smooth_quartz", "light_gray_concrete", "polished_diorite"},
         {"birch", "quartz"}, {"birch_planks", "smooth_quartz"}, {"lantern[hanging=true]", "end_rod[facing=down]"}, {"birch", "oak"}},
        {{"dark_oak", "spruce", "oak", "mangrove"}, {"dark_oak", "dark_oak", "spruce", "dark_oak"}, {"red", "green", "blue", "brown"}, {"brown", "red", "green", "purple"},
         {"white_terracotta", "smooth_sandstone", "calcite", "light_gray_terracotta"}, {"polished_granite", "polished_diorite", "polished_andesite", "smooth_quartz"},
         {"dark_oak", "spruce"}, {"dark_oak_planks", "spruce_planks"}, {"lantern[hanging=true]", "lantern[hanging=true]"}, {"dark_oak", "spruce"}},
        {{"spruce", "dark_oak", "oak", "spruce"}, {"dark_oak", "spruce", "dark_oak", "crimson"}, {"brown", "gray", "orange", "black"}, {"gray", "light_gray", "red", "white"},
         {"bricks", "light_gray_concrete", "gray_concrete", "white_concrete"}, {"polished_andesite", "polished_deepslate", "smooth_stone", "polished_andesite"},
         {"polished_andesite", "polished_deepslate"}, {"polished_andesite", "polished_deepslate"}, {"lantern[hanging=true]", "lantern[hanging=true]"}, {"spruce", "dark_oak"}},
        {{"cherry", "bamboo", "birch", "cherry"}, {"mangrove", "cherry", "oak", "bamboo"}, {"pink", "lime", "white", "green"}, {"green", "white", "pink", "yellow"},
         {"white_terracotta", "white_concrete", "calcite", "stripped_birch_wood[axis=y]"}, {"polished_diorite", "smooth_quartz", "prismarine_bricks", "polished_diorite"},
         {"cherry", "quartz"}, {"cherry_planks", "smooth_quartz"}, {"lantern[hanging=true]", "end_rod[facing=down]"}, {"cherry", "bamboo"}},
        {{"jungle", "acacia", "oak", "mangrove"}, {"mangrove", "jungle", "acacia", "dark_oak"}, {"blue", "cyan", "orange", "white"}, {"orange", "light_blue", "yellow", "red"},
         {"smooth_sandstone", "white_terracotta", "white_concrete", "smooth_sandstone"}, {"polished_granite", "terracotta", "prismarine_bricks", "smooth_quartz"},
         {"smooth_sandstone", "quartz"}, {"smooth_sandstone", "smooth_quartz"}, {"lantern[hanging=true]", "lantern[hanging=true]"}, {"jungle", "acacia"}},
        {{"spruce", "oak", "oak", "dark_oak"}, {"dark_oak", "spruce", "spruce", "oak"}, {"red", "green", "brown", "blue"}, {"brown", "red", "gray", "green"},
         {"stripped_oak_wood[axis=y]", "white_terracotta", "stripped_spruce_wood[axis=y]", "oak_planks"}, {"polished_andesite", "stone_bricks", "cobblestone", "polished_andesite"},
         {"stone_brick", "spruce"}, {"stone_bricks", "spruce_planks"}, {"lantern[hanging=true]", "lantern[hanging=true]"}, {"spruce", "oak"}},
    }};
    const Range& range = kRanges[static_cast<std::size_t>(manner)];
    Rng rng(mix_bits(seed ^ 0x7a57e));
    const int set = rng.pick(0, 3);  // wood and cloth of one set go together
    const auto at = [](const auto& names, int n) { return std::string(names[static_cast<std::size_t>(n) % names.size()]); };
    const int walls = rng.pick(0, 3), wet = rng.pick(0, 3), units = rng.pick(0, 1), light = rng.pick(0, 1), cloth = rng.pick(0, 3), cloth2 = rng.pick(0, 3);
    Taste taste{manner, wealth, at(range.wood, set), at(range.dark, set), at(range.cloth, cloth), at(range.cloth2, cloth2), at(range.counter, units), at(range.counter_block, units),
                at(range.partition, walls), at(range.wet_floor, wet), at(range.light, light), manner == Manner::modern ? "end_rod[facing=up]" : "lantern[hanging=false]", at(range.door, set)};
    seal(taste);
    return taste;
}

}  // namespace interior
