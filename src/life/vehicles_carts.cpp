// Carts, wagons and riders, for the old town and the country's tracks.
#include <format>

#include "life/vehicle_shape.hpp"

namespace {

constexpr double kCartSeat = 1.3, kWagonSeat = 1.45, kCartSeatZ = 0.75, kWagonSeatZ = 1.7;

Model cart(std::string_view load) {
    return Shape(std::format("cart {}", load))
        .wide("spruce_planks", 1.4, 0.7, 0.84, -1.2, 1.0)
        .box("oak_planks", 0.62, 0.72, 0.84, 1.3, -1.2, 0.5).box("oak_planks", -0.72, -0.62, 0.84, 1.3, -1.2, 0.5)
        .wide("oak_planks", 1.3, 0.84, 1.3, -1.25, -1.15)
        .wide("spruce_planks", 1.3, 1.18, 1.3, 0.6, 0.95)
        .box("stripped_oak_wood", 0.42, 0.5, 0.78, 0.88, 0.9, 3.2).box("stripped_oak_wood", -0.5, -0.42, 0.78, 0.88, 0.9, 3.2)
        .wide(load, 1.2, 0.84, 1.5, -1.1, 0.3)
        .wheel(0.8, -0.2, 0.12, 1.25, "stripped_spruce_wood", "iron_block").wheel(-0.8, -0.2, 0.12, 1.25, "stripped_spruce_wood", "iron_block")
        .done();
}

Model wagon(std::string_view cloth) {
    return Shape(std::format("wagon {}", cloth))
        .wide("dark_oak_planks", 1.6, 0.75, 1.35, -2.0, 1.2)
        .wide("spruce_planks", 1.4, 1.3, 1.45, 1.4, 1.95)
        .wide("dark_oak_planks", 1.5, 0.75, 0.9, 1.1, 2.1)
        .leaning(cloth, 0, 1.75, -0.45, 1.2, 1.2, 3.0, 45)
        .wide(cloth, 1.64, 1.35, 2.2, -1.9, 1.0)
        .wide("stripped_oak_wood", 0.1, 0.8, 0.92, 2.0, 4.4)
        .wheel(0.9, 1.0, 0.12, 0.95, "stripped_spruce_wood", "iron_block").wheel(-0.9, 1.0, 0.12, 0.95, "stripped_spruce_wood", "iron_block")
        .wheel(0.9, -1.3, 0.12, 1.2, "stripped_spruce_wood", "iron_block").wheel(-0.9, -1.3, 0.12, 1.2, "stripped_spruce_wood", "iron_block")
        .done();
}

}  // namespace

void add_carts(Depot& depot) {
    const std::vector<std::string> drivers{"villager|profession=farmer", "villager|profession=leatherworker", "villager|profession=fletcher", "villager|profession=mason"};
    depot.kind({"donkey cart", 5.2, 1.7, 1.9, 2.4, 1.7, 0, only(Way::old_town) | only(Way::dirt), {depot.add(cart("hay_block")), depot.add(cart("melon")), depot.add(cart("oak_log")), depot.add(cart("barrel"))}, kCartSeat, kCartSeatZ,
                {{Crew::Role::rider, drivers}, {Crew::Role::walks_ahead, {"donkey|", "mule|"}, 2.35, 0}}, {}, 0, 1.3, 0, {{0, kCartSeat, kCartSeatZ}}});
    depot.kind({"wagon", 6.7, 1.9, 2.6, 2.6, 1.6, 0, only(Way::old_town), {depot.add(wagon("white_wool")), depot.add(wagon("light_gray_wool"))}, kWagonSeat, kWagonSeatZ,
                {{Crew::Role::rider, drivers}, {Crew::Role::walks_ahead, {"horse|variant=brown", "horse|variant=chestnut"}, 3.3, 0}}, {}, 0, 1.25, 0, {{0, kWagonSeat, kWagonSeatZ}}});
    depot.kind({"rider", 2.6, 1.4, 2.4, 1.3, 2.6, 0, only(Way::old_town) | only(Way::dirt), {}, 0, 0,
                {{Crew::Role::walks_ahead, {"horse|variant=brown", "horse|variant=white", "horse|variant=dark_brown", "horse|variant=gray", "horse|variant=chestnut"}, 0, 0},
                 {Crew::Role::rider, dressed("chest=leather_chestplate")}}});
}
