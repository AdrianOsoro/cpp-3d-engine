#include "interior/blocks.hpp"

#include <algorithm>
#include <array>

namespace interior {

Matter matter_of(std::string_view state) {
    if (const auto colon = state.find(':'); colon != state.npos && colon < state.find('[')) {
        state.remove_prefix(colon + 1);
    }
    const std::string_view name = state.substr(0, state.find('['));
    if (name == "air") {
        return Matter::air;
    }
    if (name.ends_with("_door")) {
        return Matter::door;
    }
    if (name.ends_with("_carpet") || name.ends_with("_wall_banner") || name.ends_with("_wall_sign") || name.ends_with("_button") || name == "lever" || name == "tripwire_hook" ||
        name.ends_with("_pressure_plate")) {
        return Matter::passable;
    }
    if (name.ends_with("glass") || name.ends_with("glass_pane")) {
        return Matter::glass;
    }
    static constexpr std::array<std::string_view, 34> kPartial{
        "_slab", "_stairs", "_fence", "_fence_gate", "_wall", "_bars", "_trapdoor", "_chain", "torch", "candle", "_bed", "_head", "_skull", "ladder", "vine", "campfire", "cauldron", "chest",
        "anvil", "grindstone", "stonecutter", "lectern", "brewing_stand", "hopper", "bell", "end_rod", "_sign", "_rail", "fern", "_bush", "_shelf", "pot", "cake", "water"};
    const bool lantern = name.ends_with("lantern") && name != "sea_lantern" && name != "jack_o_lantern";
    if (lantern || name.starts_with("potted_") || std::ranges::any_of(kPartial, [&](std::string_view part) { return name.ends_with(part); })) {
        return Matter::other;
    }
    return Matter::solid;
}

}  // namespace interior
