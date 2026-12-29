// Which of Minecraft's blocks stop a body, and which only stand in its way to be seen.
#include <algorithm>
#include <string_view>

#include "engine/adapter/replica.hpp"

namespace replica {

namespace {

using engine::Feel;

template <std::size_t kCount>
bool ends_like(std::string_view name, const std::string_view (&ends)[kCount]) {
    return std::ranges::any_of(ends, [&](std::string_view end) { return name.ends_with(end); });
}

Feel feel_of(std::string_view state) {
    constexpr std::string_view kNoObstacle[]{
        "grass", "fern", "dead_bush", ":bush", "firefly_bush", "berry_bush", "rose_bush", "_sapling", "_tulip", "dandelion", "poppy", "azure_bluet", "daisy", "cornflower",
        "allium", "lily_of_the_valley", "blue_orchid", "torchflower", "wither_rose", "peony", "lilac", "sunflower", "wheat", "carrots", "potatoes", "beetroots", "melon_stem", "pumpkin_stem", "sugar_cane",
        "nether_wart", "_petals", "wildflowers", "leaf_litter", "_sign", "_banner", "torch", "_button", "lever", "_pressure_plate", "tripwire", "tripwire_hook", "rail", "_wire",
        "glow_lichen", "cobweb", ":fire", "soul_fire", "_coral", "_coral_fan", "crimson_roots", "warped_roots", "hanging_roots", "brown_mushroom", "red_mushroom", "structure_void"};
    constexpr std::string_view kClimbed[]{":ladder", "vine", "vines", "vines_plant", "scaffolding"};
    constexpr std::string_view kWet[]{":water", ":lava", "bubble_column", "seagrass", ":kelp", ":kelp_plant"};
    const std::string_view name = state.substr(0, state.find('['));
    if (ends_like(name, kWet)) {
        return Feel::liquid;
    }
    if (ends_like(name, kClimbed)) {
        return Feel::climbable;
    }
    const bool open_gate = name.ends_with("_fence_gate") && state.contains("open=true");
    // In the game the lowest layer of snow is walked through.
    const bool thin_snow = name.ends_with(":snow") && (!state.contains("layers=") || state.contains("layers=1"));
    return open_gate || thin_snow || ends_like(name, kNoObstacle) ? Feel::passable : Feel::solid;
}

}  // namespace

std::vector<Feel> feels_of(std::span<const std::string> names) {
    std::vector<Feel> feels;
    feels.reserve(names.size());
    for (const std::string& name : names) {
        feels.push_back(feel_of(name));
    }
    return feels;
}

}  // namespace replica
